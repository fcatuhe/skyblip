#if defined(__ZEPHYR__)

#include "hardware/platform/zephyr/station_network.h"

#include <errno.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/tls_credentials.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "core/dfu/image.h"
#include "core/uplink/callsign_directory.h"
#include "core/uplink/metar_report.h"
#include "hardware/platform/zephyr/loop_wake.h"

#if defined(CONFIG_ESP_SPIRAM)
#define SKYBLIP_EXTERNAL_RAM Z_GENERIC_SECTION(.ext_ram.bss.station_network)
#else
#define SKYBLIP_EXTERNAL_RAM
#endif

namespace skyblip::platform::zephyr {

namespace {

constexpr char kServerHost[] = "skyblip.eu";
constexpr char kServerOrigin[] = "https://skyblip.eu";
constexpr uint16_t kServerPort = 443;
constexpr char kManifestPath[] = "/briefing/skypost/manifest";
constexpr char kNotTrackedPath[] = "/briefing/skypost/not_tracked";
constexpr char kKeepalive[] = "# skyPost\r\n";

constexpr sec_tag_t kRootsTag = 1;
constexpr uint16_t kHttpOk = 200;
constexpr uint16_t kHttpPartialContent = 206;
constexpr int kStreamPriority = 10;
constexpr size_t kStreamStackBytes = 10240;
constexpr size_t kStreamRingBytes = 16384;

const uint8_t kTlsRoots[] = {
#include "tls_roots.pem.inc"
    0x00};

K_THREAD_STACK_DEFINE(g_adsbfi_stack, kStreamStackBytes);
K_THREAD_STACK_DEFINE(g_server_stack, kStreamStackBytes);
SKYBLIP_EXTERNAL_RAM uint8_t g_adsbfi_ring[kStreamRingBytes];
SKYBLIP_EXTERNAL_RAM uint8_t g_server_ring[kStreamRingBytes];
SKYBLIP_EXTERNAL_RAM uint8_t g_adsbfi_receive[HttpsStream::kReceiveBytes];
SKYBLIP_EXTERNAL_RAM uint8_t g_server_receive[HttpsStream::kReceiveBytes];

class Locked {
   public:
    explicit Locked(struct k_mutex& mutex) : mutex_(mutex) { k_mutex_lock(&mutex_, K_FOREVER); }
    ~Locked() { k_mutex_unlock(&mutex_); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;

   private:
    struct k_mutex& mutex_;
};

template <size_t kBytes>
bool copy_text(char (&out)[kBytes], const char* text) {
    const size_t bytes = std::strlen(text);
    if (bytes == 0 || bytes >= kBytes) return false;
    std::memcpy(out, text, bytes + 1);
    return true;
}

struct net_sockaddr* plain(struct net_sockaddr_in& address) {
    return reinterpret_cast<struct net_sockaddr*>(&address);
}

ports::WifiJoinError join_error_of(enum wifi_conn_status status) {
    switch (status) {
        case WIFI_STATUS_CONN_SUCCESS: return ports::WifiJoinError::None;
        case WIFI_STATUS_CONN_WRONG_PASSWORD: return ports::WifiJoinError::WrongPassword;
        case WIFI_STATUS_CONN_TIMEOUT: return ports::WifiJoinError::TimedOut;
        case WIFI_STATUS_CONN_AP_NOT_FOUND: return ports::WifiJoinError::NotFound;
        default: return ports::WifiJoinError::Failed;
    }
}

}

WifiLink* WifiLink::self_ = nullptr;

Status WifiLink::begin() {
    self_ = this;
    k_work_init(&work_, on_work);
    iface_ = net_if_get_wifi_sta();
    if (iface_ == nullptr) return Status::Down;
    net_mgmt_init_event_callback(&wifi_events_, on_wifi,
                                 NET_EVENT_WIFI_CONNECT_RESULT | NET_EVENT_WIFI_DISCONNECT_RESULT);
    net_mgmt_add_event_callback(&wifi_events_);
    net_mgmt_init_event_callback(&address_events_, on_address, NET_EVENT_IPV4_DHCP_BOUND);
    net_mgmt_add_event_callback(&address_events_);
    return Status::Ok;
}

Status WifiLink::configure(const char* ssid, const char* passphrase) {
    const size_t ssid_bytes = std::strlen(ssid);
    const size_t passphrase_bytes = std::strlen(passphrase);
    if (ssid_bytes == 0 || ssid_bytes > ports::WifiState::kSsidBytes ||
        passphrase_bytes > kPassphraseBytes)
        return Status::Invalid;
    const k_spinlock_key_t key = k_spin_lock(&lock_);
    const bool was_joined = state_.status != ports::WifiStatus::Disconnected;
    state_ = {};
    associated_ = false;
    std::memcpy(state_.ssid, ssid, ssid_bytes);
    std::memcpy(passphrase_, passphrase, passphrase_bytes + 1);
    k_spin_unlock(&lock_, key);
    tried_ms_.reset();
    if (was_joined) ask(kLeave);
    return Status::Ok;
}

ports::WifiState WifiLink::state() const {
    const k_spinlock_key_t key = k_spin_lock(&lock_);
    const ports::WifiState state = state_;
    k_spin_unlock(&lock_, key);
    return state;
}

void WifiLink::tick(uint32_t now_ms) {
    if (iface_ == nullptr) return;
    Job job = kMeasure;
    bool due = false;
    const k_spinlock_key_t key = k_spin_lock(&lock_);
    const bool named = state_.ssid[0] != '\0';
    if (named && state_.status == ports::WifiStatus::Connected) {
        due = now_ms - measured_ms_ >= kSignalPeriodMs;
        if (due) measured_ms_ = now_ms;
    } else if (named && state_.status == ports::WifiStatus::Connecting) {
        job = kLeave;
        due = !tried_ms_ || now_ms - *tried_ms_ >= kJoinTimeoutMs;
        if (due) {
            state_.join_error =
                associated_ ? ports::WifiJoinError::NoAddress : ports::WifiJoinError::TimedOut;
            associated_ = false;
            state_.status = ports::WifiStatus::Disconnected;
            tried_ms_ = now_ms;
        }
    } else if (named) {
        job = kJoin;
        due = !tried_ms_ || now_ms - *tried_ms_ >= kJoinRetryPeriodMs;
        if (due) {
            state_.status = ports::WifiStatus::Connecting;
            tried_ms_ = now_ms;
        }
    }
    k_spin_unlock(&lock_, key);
    if (due) ask(job);
}

void WifiLink::ask(Job job) {
    atomic_set_bit(&jobs_, job);
    (void)k_work_submit(&work_);
}

void WifiLink::on_work(struct k_work*) {
    if (atomic_test_and_clear_bit(&self_->jobs_, kLeave)) self_->leave();
    if (atomic_test_and_clear_bit(&self_->jobs_, kJoin)) self_->join();
    if (atomic_test_and_clear_bit(&self_->jobs_, kMeasure)) self_->measure();
}

void WifiLink::leave() { (void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, iface_, nullptr, 0); }

void WifiLink::join() {
    char ssid[ports::WifiState::kSsidBytes + 1];
    char passphrase[kPassphraseBytes + 1];
    const k_spinlock_key_t key = k_spin_lock(&lock_);
    std::memcpy(ssid, state_.ssid, sizeof(ssid));
    std::memcpy(passphrase, passphrase_, sizeof(passphrase));
    k_spin_unlock(&lock_, key);

    struct wifi_connect_req_params wanted{};
    wanted.ssid = reinterpret_cast<const uint8_t*>(ssid);
    wanted.ssid_length = static_cast<uint8_t>(std::strlen(ssid));
    wanted.psk = reinterpret_cast<const uint8_t*>(passphrase);
    wanted.psk_length = static_cast<uint8_t>(std::strlen(passphrase));
    wanted.security =
        wanted.psk_length > 0 ? WIFI_SECURITY_TYPE_WPA_AUTO_PERSONAL : WIFI_SECURITY_TYPE_NONE;
    wanted.channel = WIFI_CHANNEL_ANY;
    wanted.band = WIFI_FREQ_BAND_UNKNOWN;
    wanted.mfp = WIFI_MFP_OPTIONAL;
    if (net_mgmt(NET_REQUEST_WIFI_CONNECT, iface_, &wanted, sizeof(wanted)) != 0)
        lose_link(ports::WifiJoinError::Failed);
}

void WifiLink::measure() {
    struct wifi_iface_status status{};
    if (net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, iface_, &status, sizeof(status)) != 0) return;
    const k_spinlock_key_t key = k_spin_lock(&lock_);
    if (state_.status == ports::WifiStatus::Connected)
        state_.rssi_dbm = static_cast<int8_t>(CLAMP(status.rssi, INT8_MIN, 0));
    k_spin_unlock(&lock_, key);
}

void WifiLink::lose_link(std::optional<ports::WifiJoinError> error) {
    const k_spinlock_key_t key = k_spin_lock(&lock_);
    const bool was_connected = state_.status == ports::WifiStatus::Connected;
    state_.status = ports::WifiStatus::Disconnected;
    state_.rssi_dbm = 0;
    state_.ip_v4 = 0;
    associated_ = false;
    if (error)
        state_.join_error = *error;
    else if (was_connected)
        state_.join_error = ports::WifiJoinError::None;
    k_spin_unlock(&lock_, key);
}

void WifiLink::on_wifi(struct net_mgmt_event_callback* callback, uint64_t event, struct net_if*) {
    if (event == NET_EVENT_WIFI_DISCONNECT_RESULT) {
        self_->lose_link();
    } else if (event == NET_EVENT_WIFI_CONNECT_RESULT) {
        const auto* result = static_cast<const struct wifi_status*>(callback->info);
        if (result == nullptr) {
            self_->lose_link(ports::WifiJoinError::Failed);
        } else if (result->status != 0) {
            self_->lose_link(join_error_of(result->conn_status));
        } else {
            const k_spinlock_key_t key = k_spin_lock(&self_->lock_);
            if (self_->state_.status != ports::WifiStatus::Disconnected) self_->associated_ = true;
            k_spin_unlock(&self_->lock_, key);
        }
    }
    g_loop_wake.wake();
}

void WifiLink::on_address(struct net_mgmt_event_callback*, uint64_t, struct net_if* iface) {
    if (iface != self_->iface_) return;
    const struct net_in_addr* address = net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED);
    if (address == nullptr) return;
    const k_spinlock_key_t key = k_spin_lock(&self_->lock_);
    if (self_->state_.status != ports::WifiStatus::Disconnected) {
        self_->state_.status = ports::WifiStatus::Connected;
        self_->state_.join_error = ports::WifiJoinError::None;
        self_->state_.ip_v4 = net_ntohl(address->s_addr);
    }
    k_spin_unlock(&self_->lock_, key);
    self_->ask(kMeasure);
    g_loop_wake.wake();
}

AprsFeed* AprsFeed::self_ = nullptr;

void AprsFeed::begin(const char* callsign, const char* version) {
    self_ = this;
    (void)copy_text(callsign_, callsign);
    (void)copy_text(version_, version);
}

Status AprsFeed::connect(const char* host, uint16_t port, const char* filter) {
    disconnect();
    error_ = ports::FeedError::None;
    const int written =
        std::snprintf(login_, sizeof(login_), "user %s pass -1 vers skyPost %s filter %s\r\n",
                      callsign_, version_, filter);
    if (written <= 0 || static_cast<size_t>(written) >= sizeof(login_) || host[0] == '\0')
        return fail(ports::FeedError::RequestRejected);
    login_bytes_ = static_cast<size_t>(written);
    server_ = {};
    server_.sin_family = NET_AF_INET;
    server_.sin_port = net_htons(port);
    if (net_addr_pton(NET_AF_INET, host, &server_.sin_addr) == 0) return open_socket();
    stage_ = Stage::Resolving;
    const atomic_val_t query = atomic_get(&query_);
    atomic_set(&answer_, 0);
    if (dns_get_addr_info(host, DNS_QUERY_TYPE_A, &dns_id_, on_name,
                          reinterpret_cast<void*>(static_cast<uintptr_t>(query)),
                          kNameTimeoutMs) != 0)
        return fail(ports::FeedError::NameNotResolved);
    return Status::Ok;
}

void AprsFeed::on_name(enum dns_resolve_status status, struct dns_addrinfo* info, void* token) {
    if (static_cast<uintptr_t>(atomic_get(&self_->query_)) != reinterpret_cast<uintptr_t>(token))
        return;
    if (status == DNS_EAI_INPROGRESS && info != nullptr && info->ai_family == NET_AF_INET) {
        const auto* found = reinterpret_cast<const struct net_sockaddr_in*>(&info->ai_addr);
        (void)atomic_cas(&self_->answer_, 0, static_cast<atomic_val_t>(found->sin_addr.s_addr));
    } else if (status != DNS_EAI_INPROGRESS) {
        (void)atomic_cas(&self_->answer_, 0, static_cast<atomic_val_t>(NET_INADDR_BROADCAST));
    }
    g_loop_wake.wake();
}

void AprsFeed::disconnect() {
    atomic_inc(&query_);
    if (stage_ == Stage::Resolving) (void)dns_cancel_addr_info(dns_id_);
    if (socket_ >= 0) (void)zsock_close(socket_);
    socket_ = -1;
    stage_ = Stage::Closed;
    assembler_.reset();
    received_bytes_ = 0;
    taken_bytes_ = 0;
}

Status AprsFeed::fail(ports::FeedError error) {
    disconnect();
    error_ = error;
    return Status::Down;
}

Status AprsFeed::open_socket() {
    socket_ = zsock_socket(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    if (socket_ < 0) return fail(ports::FeedError::NoNetwork);
    const int flags = zsock_fcntl(socket_, ZVFS_F_GETFL, 0);
    if (flags < 0 || zsock_fcntl(socket_, ZVFS_F_SETFL, flags | ZVFS_O_NONBLOCK) != 0)
        return fail(ports::FeedError::NoNetwork);
    if (zsock_connect(socket_, plain(server_), sizeof(server_)) != 0 && errno != EINPROGRESS)
        return fail(ports::FeedError::ConnectionRefused);
    stage_ = Stage::Connecting;
    return Status::Ok;
}

Status AprsFeed::finish_connect() {
    struct zsock_pollfd waited{socket_, ZSOCK_POLLOUT, 0};
    const int ready = zsock_poll(&waited, 1, 0);
    if (ready == 0) return Status::WouldBlock;
    int problem = 0;
    net_socklen_t bytes = sizeof(problem);
    if (ready < 0 || (waited.revents & (ZSOCK_POLLERR | ZSOCK_POLLHUP | ZSOCK_POLLNVAL)) != 0 ||
        zsock_getsockopt(socket_, ZSOCK_SOL_SOCKET, ZSOCK_SO_ERROR, &problem, &bytes) != 0 ||
        problem != 0 || !send(login_, login_bytes_))
        return fail(ports::FeedError::ConnectionRefused);
    stage_ = Stage::Online;
    return Status::Ok;
}

Status AprsFeed::advance() {
    if (stage_ == Stage::Resolving) {
        const auto answer = static_cast<uint32_t>(atomic_get(&answer_));
        if (answer == 0) return Status::WouldBlock;
        if (answer == NET_INADDR_BROADCAST) return fail(ports::FeedError::NameNotResolved);
        server_.sin_addr.s_addr = answer;
        const Status opened = open_socket();
        if (!is_ok(opened)) return opened;
    }
    if (stage_ == Stage::Connecting) return finish_connect();
    return stage_ == Stage::Online ? Status::Ok : Status::Down;
}

bool AprsFeed::send(const char* text, size_t bytes) {
    return zsock_send(socket_, text, bytes, ZSOCK_MSG_DONTWAIT) == static_cast<ssize_t>(bytes);
}

Status AprsFeed::fill() {
    const ssize_t received =
        zsock_recv(socket_, received_.data(), received_.size(), ZSOCK_MSG_DONTWAIT);
    if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return Status::WouldBlock;
    if (received <= 0) return fail(ports::FeedError::ClosedByServer);
    received_bytes_ = static_cast<size_t>(received);
    taken_bytes_ = 0;
    return Status::Ok;
}

Status AprsFeed::poll_line(char* out, size_t capacity, size_t& out_bytes) {
    out_bytes = 0;
    const Status ready = advance();
    if (!is_ok(ready)) return ready;
    for (;;) {
        while (taken_bytes_ < received_bytes_) {
            const Status fed = assembler_.feed(received_[taken_bytes_++]);
            if (fed == Status::Full) {
                error_ = ports::FeedError::LineTooLong;
                return fed;
            }
            if (is_ok(fed)) return assembler_.take(out, capacity, out_bytes);
        }
        const Status filled = fill();
        if (!is_ok(filled)) return filled;
    }
}

Status AprsFeed::send_keepalive() {
    if (stage_ != Stage::Online) return Status::Down;
    if (!send(kKeepalive, sizeof(kKeepalive) - 1)) return fail(ports::FeedError::ClosedByServer);
    return Status::Ok;
}

Status HttpsStream::begin(const Room& room, const char* thread_name, const char* user_agent) {
    receive_ = room.receive;
    user_agent_ = user_agent;
    k_mutex_init(&mutex_);
    k_sem_init(&wanted_, 0, 1);
    k_sem_init(&space_, 0, 1);
    ring_buf_init(&ring_, static_cast<uint32_t>(room.ring.size()), room.ring.data());
    const k_tid_t thread =
        k_thread_create(&thread_, room.stack, room.stack_bytes, entry, this, nullptr, nullptr,
                        K_PRIO_PREEMPT(kStreamPriority), 0, K_NO_WAIT);
    return k_thread_name_set(thread, thread_name) == 0 ? Status::Ok : Status::Down;
}

Status HttpsStream::open(const char* host, uint16_t port, const char* path, uint32_t offset_bytes) {
    Request request{};
    if (!copy_text(request.host, host) || !copy_text(request.path, path)) return Status::Invalid;
    request.port = port;
    request.offset_bytes = offset_bytes;
    {
        const Locked locked(mutex_);
        generation_++;
        request_ = request;
        ring_buf_reset(&ring_);
        error_ = ports::FeedError::None;
        stage_ = Stage::Running;
    }
    k_sem_give(&space_);
    k_sem_give(&wanted_);
    return Status::Ok;
}

void HttpsStream::close() {
    {
        const Locked locked(mutex_);
        generation_++;
        ring_buf_reset(&ring_);
        stage_ = Stage::Idle;
    }
    k_sem_give(&space_);
}

Status HttpsStream::read(ByteSpan out, size_t& out_bytes) {
    const Locked locked(mutex_);
    out_bytes = ring_buf_get(&ring_, out.data(), static_cast<uint32_t>(out.size()));
    if (out_bytes > 0) {
        k_sem_give(&space_);
        return Status::Ok;
    }
    switch (stage_) {
        case Stage::Running: return Status::WouldBlock;
        case Stage::Finished: return Status::Ok;
        default: return Status::Down;
    }
}

void HttpsStream::entry(void* self, void*, void*) { static_cast<HttpsStream*>(self)->run(); }

void HttpsStream::run() {
    for (;;) {
        if (k_sem_take(&wanted_, socket_ >= 0 ? K_MSEC(kIdleHoldMs) : K_FOREVER) != 0) {
            hang_up();
            continue;
        }
        {
            const Locked locked(mutex_);
            if (stage_ != Stage::Running) continue;
            serving_ = request_;
            served_generation_ = generation_;
        }
        const ports::FeedError outcome = fetch();
        {
            const Locked locked(mutex_);
            if (served_generation_ == generation_ && stage_ == Stage::Running) {
                error_ = outcome;
                stage_ = outcome == ports::FeedError::None ? Stage::Finished : Stage::Failed;
            }
        }
        g_loop_wake.wake();
    }
}

bool HttpsStream::cancelled() {
    const Locked locked(mutex_);
    return served_generation_ != generation_ || stage_ != Stage::Running;
}

void HttpsStream::hang_up() {
    if (socket_ >= 0) (void)zsock_close(socket_);
    socket_ = -1;
}

ports::FeedError HttpsStream::fetch() {
    if (socket_ >= 0 &&
        (std::strcmp(dialled_host_, serving_.host) != 0 || dialled_port_ != serving_.port))
        hang_up();
    for (;;) {
        const bool reused = socket_ >= 0;
        if (!reused) {
            const ports::FeedError dialled = dial();
            if (dialled != ports::FeedError::None) {
                hang_up();
                return dialled;
            }
        }
        bool heard = false;
        const ports::FeedError outcome = exchange(heard);
        if (outcome != ports::FeedError::None || !keep_alive_) hang_up();
        const bool went_stale = reused && !heard && outcome != ports::FeedError::None;
        if (!went_stale || cancelled()) return outcome;
    }
}

ports::FeedError HttpsStream::dial() {
    char port[6];
    std::snprintf(port, sizeof(port), "%u", static_cast<unsigned>(serving_.port));
    struct zsock_addrinfo hints{};
    hints.ai_family = NET_AF_INET;
    hints.ai_socktype = NET_SOCK_STREAM;
    struct zsock_addrinfo* found = nullptr;
    if (zsock_getaddrinfo(serving_.host, port, &hints, &found) != 0 || found == nullptr)
        return ports::FeedError::NameNotResolved;
    struct net_sockaddr_in server{};
    std::memcpy(&server, found->ai_addr, sizeof(server));
    zsock_freeaddrinfo(found);

    socket_ = zsock_socket(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TLS_1_2);
    if (socket_ < 0) return ports::FeedError::NoNetwork;
    const sec_tag_t tags[] = {kRootsTag};
    const int verify = ZSOCK_TLS_PEER_VERIFY_REQUIRED;
    const struct zsock_timeval patience{kReplyTimeoutMs / 1000, 0};
    if (zsock_setsockopt(socket_, ZSOCK_SOL_TLS, ZSOCK_TLS_SEC_TAG_LIST, tags, sizeof(tags)) != 0 ||
        zsock_setsockopt(socket_, ZSOCK_SOL_TLS, ZSOCK_TLS_PEER_VERIFY, &verify, sizeof(verify)) !=
            0 ||
        zsock_setsockopt(socket_, ZSOCK_SOL_TLS, ZSOCK_TLS_HOSTNAME, serving_.host,
                         static_cast<net_socklen_t>(std::strlen(serving_.host) + 1)) != 0 ||
        zsock_setsockopt(socket_, ZSOCK_SOL_SOCKET, ZSOCK_SO_RCVTIMEO, &patience,
                         sizeof(patience)) != 0 ||
        zsock_setsockopt(socket_, ZSOCK_SOL_SOCKET, ZSOCK_SO_SNDTIMEO, &patience,
                         sizeof(patience)) != 0)
        return ports::FeedError::NoNetwork;
    if (zsock_connect(socket_, plain(server), sizeof(server)) != 0)
        return errno == ETIMEDOUT ? ports::FeedError::TimedOut
                                  : ports::FeedError::ConnectionRefused;
    std::memcpy(dialled_host_, serving_.host, sizeof(dialled_host_));
    dialled_port_ = serving_.port;
    return ports::FeedError::None;
}

bool HttpsStream::send_request() {
    char text[kRequestBytes];
    char range[40]{};
    if (serving_.offset_bytes > 0)
        std::snprintf(range, sizeof(range), "Range: bytes=%lu-\r\n",
                      static_cast<unsigned long>(serving_.offset_bytes));
    const int written =
        std::snprintf(text, sizeof(text),
                      "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: */*\r\n%s\r\n",
                      serving_.path, serving_.host, user_agent_, range);
    if (written <= 0 || static_cast<size_t>(written) >= sizeof(text)) return false;
    for (ssize_t sent = 0; sent < written;) {
        const ssize_t now =
            zsock_send(socket_, text + sent, static_cast<size_t>(written - sent), 0);
        if (now <= 0) return false;
        sent += now;
    }
    return true;
}

ports::FeedError HttpsStream::exchange(bool& heard) {
    static constexpr struct http_parser_settings kSettings{
        .on_headers_complete = on_headers, .on_body = on_body, .on_message_complete = on_complete};
    http_parser_init(&parser_, HTTP_RESPONSE);
    parser_.data = this;
    skip_bytes_ = serving_.offset_bytes;
    complete_ = false;
    keep_alive_ = false;
    refusal_ = ports::FeedError::None;
    if (!send_request()) return ports::FeedError::ClosedByServer;
    while (!complete_) {
        const ssize_t received = zsock_recv(socket_, receive_.data(), receive_.size(), 0);
        if (received < 0)
            return errno == EAGAIN || errno == ETIMEDOUT ? ports::FeedError::TimedOut
                                                         : ports::FeedError::ClosedByServer;
        const size_t bytes = static_cast<size_t>(received);
        heard = heard || bytes > 0;
        const size_t parsed = http_parser_execute(
            &parser_, &kSettings, reinterpret_cast<const char*>(receive_.data()), bytes);
        if (refusal_ != ports::FeedError::None) return refusal_;
        if (parser_.http_errno != HPE_OK || parsed != bytes)
            return ports::FeedError::RequestRejected;
        if (bytes == 0 && !complete_) return ports::FeedError::ClosedByServer;
        if (cancelled()) return ports::FeedError::ClosedByServer;
    }
    return ports::FeedError::None;
}

int HttpsStream::on_headers(struct http_parser* parser) {
    HttpsStream& self = *static_cast<HttpsStream*>(parser->data);
    if (parser->status_code == kHttpPartialContent) {
        self.skip_bytes_ = 0;
    } else if (parser->status_code != kHttpOk) {
        self.refusal_ = ports::FeedError::RequestRejected;
        return -1;
    }
    return 0;
}

int HttpsStream::on_body(struct http_parser* parser, const char* at, size_t bytes) {
    HttpsStream& self = *static_cast<HttpsStream*>(parser->data);
    const size_t skipped = std::min<size_t>(self.skip_bytes_, bytes);
    self.skip_bytes_ -= static_cast<uint32_t>(skipped);
    if (self.deliver(reinterpret_cast<const uint8_t*>(at) + skipped, bytes - skipped)) return 0;
    self.refusal_ = ports::FeedError::ClosedByServer;
    return -1;
}

int HttpsStream::on_complete(struct http_parser* parser) {
    HttpsStream& self = *static_cast<HttpsStream*>(parser->data);
    self.complete_ = true;
    self.keep_alive_ = http_should_keep_alive(parser) != 0;
    return 0;
}

bool HttpsStream::deliver(const uint8_t* data, size_t bytes) {
    size_t placed = 0;
    while (placed < bytes) {
        uint32_t now = 0;
        {
            const Locked locked(mutex_);
            if (served_generation_ != generation_ || stage_ != Stage::Running) return false;
            now = ring_buf_put(&ring_, data + placed, static_cast<uint32_t>(bytes - placed));
        }
        placed += now;
        if (now > 0) {
            g_loop_wake.wake();
        } else if (k_sem_take(&space_, K_MSEC(kReaderTimeoutMs)) != 0) {
            const Locked locked(mutex_);
            if (served_generation_ == generation_) {
                ring_buf_reset(&ring_);
                stage_ = Stage::Abandoned;
            }
            return false;
        }
    }
    return true;
}

Status AdsbFiFeed::connect(const char* host, uint16_t port, const char* path) {
    answer_ = nullptr;
    filled_bytes_ = 0;
    asked_ = is_ok(stream_.open(host, port, path, 0));
    error_ = asked_ ? ports::FeedError::None : ports::FeedError::RequestRejected;
    return asked_ ? Status::Ok : Status::Down;
}

void AdsbFiFeed::disconnect() {
    if (asked_) stream_.close();
    asked_ = false;
}

Status AdsbFiFeed::poll_line(char* out, size_t capacity, size_t& out_bytes) {
    out_bytes = 0;
    if (!asked_) return Status::Down;
    if (answer_ == nullptr) answer_ = out;
    if (answer_ != out) return Status::Invalid;
    for (;;) {
        if (filled_bytes_ >= capacity) {
            error_ = ports::FeedError::LineTooLong;
            return Status::Full;
        }
        size_t bytes = 0;
        const Status status = stream_.read(
            ByteSpan(reinterpret_cast<uint8_t*>(out) + filled_bytes_, capacity - filled_bytes_),
            bytes);
        if (status == Status::WouldBlock) return status;
        if (!is_ok(status)) {
            error_ = stream_.error();
            return status;
        }
        if (bytes == 0) {
            out_bytes = filled_bytes_;
            return Status::Ok;
        }
        filled_bytes_ += bytes;
    }
}

bool UpdateServer::claim(Task task, const char* path, uint32_t offset_bytes) {
    const uint32_t now_ms = k_uptime_get_32();
    const bool held = task_ != Task::None && now_ms - touched_ms_ < kTaskHoldMs;
    if (task_ != task && held) return false;
    touched_ms_ = now_ms;
    if (task_ == task && position_bytes_ == offset_bytes &&
        stream_.stage() != HttpsStream::Stage::Abandoned)
        return true;
    task_ = task;
    position_bytes_ = offset_bytes;
    answer_bytes_ = 0;
    if (!is_ok(stream_.open(kServerHost, kServerPort, path, offset_bytes))) finish();
    return true;
}

Status UpdateServer::gather(size_t wanted_bytes, bool& gathered) {
    gathered = false;
    while (answer_bytes_ < wanted_bytes) {
        size_t bytes = 0;
        const Status status = stream_.read(
            ByteSpan(answer_).subspan(answer_bytes_, wanted_bytes - answer_bytes_), bytes);
        if (status == Status::WouldBlock) return status;
        if (!is_ok(status)) {
            finish();
            return status;
        }
        if (bytes == 0) break;
        answer_bytes_ += bytes;
    }
    gathered = true;
    stream_.close();
    finish();
    return Status::Ok;
}

const char* UpdateServer::image_path() const { return entry_.url + sizeof(kServerOrigin) - 1; }

Status UpdateServer::check_update(const ports::ImageVersion&, ports::UpdateManifest& out) {
    if (task_ == Task::Header) return read_image_header(out);
    if (!claim(Task::Manifest, kManifestPath, 0)) return Status::WouldBlock;
    return read_manifest(out);
}

Status UpdateServer::read_manifest(ports::UpdateManifest& out) {
    bool gathered = false;
    const Status status = gather(answer_.size(), gathered);
    if (!gathered) return status;
    dfu::ReleaseEntry offered{};
    const Status parsed = dfu::parse_release_manifest(reinterpret_cast<const char*>(answer_.data()),
                                                      answer_bytes_, track_, offered);
    if (parsed == Status::NotFound) return parsed;
    const size_t origin_bytes = sizeof(kServerOrigin) - 1;
    if (!is_ok(parsed) || std::strncmp(offered.url, kServerOrigin, origin_bytes) != 0 ||
        offered.url[origin_bytes] != '/')
        return Status::Down;
    entry_ = offered;
    if (!entry_.build_known)
        return claim(Task::Header, image_path(), 0) ? Status::WouldBlock : Status::Down;
    out = entry_.manifest;
    return Status::Ok;
}

Status UpdateServer::read_image_header(ports::UpdateManifest& out) {
    if (!claim(Task::Header, image_path(), 0)) return Status::WouldBlock;
    bool gathered = false;
    const Status status = gather(dfu::kImageHeaderBytes, gathered);
    if (!gathered) return status;
    dfu::ImageHeader header{};
    if (!dfu::read_header(answer_.data(), answer_bytes_, header)) return Status::Down;
    entry_.manifest.version = header.version;
    entry_.build_known = true;
    out = entry_.manifest;
    return Status::Ok;
}

Status UpdateServer::serve(uint32_t length_bytes, ByteSpan out, size_t& out_bytes) {
    const Status status = stream_.read(out, out_bytes);
    if (status == Status::WouldBlock) return status;
    position_bytes_ += static_cast<uint32_t>(out_bytes);
    if (!is_ok(status) || out_bytes == 0 || position_bytes_ >= length_bytes) finish();
    return status;
}

Status UpdateServer::fetch_not_tracked(uint32_t offset_bytes, ByteSpan out, size_t& out_bytes) {
    out_bytes = 0;
    if (!claim(Task::List, kNotTrackedPath, offset_bytes)) return Status::WouldBlock;
    return serve(UINT32_MAX, out, out_bytes);
}

Status UpdateServer::download_chunk(const ports::UpdateManifest& manifest, uint32_t offset_bytes,
                                    ByteSpan out, size_t& out_bytes) {
    out_bytes = 0;
    if (entry_.url[0] == '\0' || manifest.version != entry_.manifest.version)
        return Status::NotFound;
    if (!claim(Task::Image, image_path(), offset_bytes)) return Status::WouldBlock;
    return serve(manifest.image_bytes, out, out_bytes);
}

Status UpdateServer::fetch_metar(int32_t latitude_1e7, int32_t longitude_1e7,
                                 ports::MetarReport& out) {
    char path[uplink::kMetarPathBytes];
    if (uplink::format_metar_path(path, sizeof(path), latitude_1e7, longitude_1e7) == 0)
        return Status::Invalid;
    if (!claim(Task::Metar, path, 0)) return Status::WouldBlock;
    bool gathered = false;
    const Status status = gather(answer_.size(), gathered);
    if (!gathered) return status;
    return uplink::parse_metar_report(reinterpret_cast<const char*>(answer_.data()), answer_bytes_,
                                      out);
}

Status UpdateServer::fetch_callsigns(const uint32_t* packed_ids, size_t id_count,
                                     ports::CallsignEntry* out, size_t capacity,
                                     size_t& out_count) {
    out_count = 0;
    char path[uplink::kCallsignsPathBytes];
    if (uplink::format_callsigns_path(path, sizeof(path), packed_ids, id_count) == 0)
        return Status::Invalid;
    if (!claim(Task::Callsigns, path, 0)) return Status::WouldBlock;
    bool gathered = false;
    const Status status = gather(answer_.size(), gathered);
    if (!gathered) return status;
    return uplink::parse_callsigns_response(reinterpret_cast<const char*>(answer_.data()),
                                            answer_bytes_, out, capacity, out_count);
}

Status StationNetwork::begin(const char* callsign, const char* version) {
    std::snprintf(user_agent_, sizeof(user_agent_), "skyPost/%s", version);
    ogn_.begin(callsign, version);
    const int trusted =
        tls_credential_add(kRootsTag, TLS_CREDENTIAL_CA_CERTIFICATE, kTlsRoots, sizeof(kTlsRoots));
    const Status adsbfi = adsbfi_stream_.begin(
        {g_adsbfi_stack, K_THREAD_STACK_SIZEOF(g_adsbfi_stack), g_adsbfi_ring, g_adsbfi_receive},
        "adsbfi", user_agent_);
    const Status server = server_stream_.begin(
        {g_server_stack, K_THREAD_STACK_SIZEOF(g_server_stack), g_server_ring, g_server_receive},
        "server", user_agent_);
    const Status wifi = wifi_.begin();
    if (trusted != 0) return Status::Down;
    if (!is_ok(adsbfi) || !is_ok(server)) return Status::Down;
    return wifi;
}

}
#endif
