#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_STATION_NETWORK_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_STATION_NETWORK_H
#if defined(__ZEPHYR__)

#include <zephyr/kernel.h>
#include <zephyr/net/dns_resolve.h>
#include <zephyr/net/http/parser.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/ring_buffer.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/dfu/release_manifest.h"
#include "core/util/span.h"
#include "hardware/platform/line_assembler.h"
#include "ports/station_network.h"

namespace skyblip::platform::zephyr {

constexpr size_t kHostNameBytes = 64;

class WifiLink : public ports::WifiLink {
   public:
    static constexpr uint32_t kJoinRetryPeriodMs = 10000;
    static constexpr uint32_t kJoinTimeoutMs = 30000;
    static constexpr uint32_t kSignalPeriodMs = 5000;

    Status begin();

    Status configure(const char* ssid, const char* passphrase) override;
    ports::WifiState state() const override;
    void tick(uint32_t now_ms) override;

   private:
    enum Job : int { kLeave, kJoin, kMeasure };

    static void on_wifi(struct net_mgmt_event_callback*, uint64_t event, struct net_if* iface);
    static void on_address(struct net_mgmt_event_callback*, uint64_t event, struct net_if* iface);
    static void on_work(struct k_work*);
    void ask(Job job);
    void leave();
    void join();
    void measure();
    void lose_link(std::optional<ports::WifiJoinError> error = std::nullopt);

    static WifiLink* self_;

    struct net_if* iface_{nullptr};
    struct net_mgmt_event_callback wifi_events_{};
    struct net_mgmt_event_callback address_events_{};
    struct k_work work_{};
    atomic_t jobs_{ATOMIC_INIT(0)};
    mutable struct k_spinlock lock_{};
    ports::WifiState state_{};
    bool associated_{false};
    char passphrase_[kPassphraseBytes + 1]{};
    std::optional<uint32_t> tried_ms_{};
    uint32_t measured_ms_{0};
};

class AprsFeed : public ports::FeedTransport {
   public:
    static constexpr int32_t kNameTimeoutMs = 8000;
    static constexpr size_t kCallsignBytes = 10;
    static constexpr size_t kVersionBytes = 16;

    void begin(const char* callsign, const char* version);

    Status connect(const char* host, uint16_t port, const char* filter) override;
    void disconnect() override;
    bool connected() const override { return stage_ == Stage::Online; }
    Status poll_line(char* out, size_t capacity, size_t& out_bytes) override;
    Status send_keepalive() override;
    ports::FeedError last_error() const override { return error_; }

   private:
    static constexpr size_t kLineBytes = 512;
    static constexpr size_t kReceiveBytes = 512;
    static constexpr size_t kLoginBytes = 192;

    enum class Stage : uint8_t { Closed, Resolving, Connecting, Online };

    static void on_name(enum dns_resolve_status status, struct dns_addrinfo* info, void* token);
    Status fail(ports::FeedError error);
    Status advance();
    Status open_socket();
    Status finish_connect();
    Status fill();
    bool send(const char* text, size_t bytes);

    static AprsFeed* self_;

    char callsign_[kCallsignBytes]{};
    char version_[kVersionBytes]{};
    char login_[kLoginBytes]{};
    size_t login_bytes_{0};
    struct net_sockaddr_in server_{};
    Stage stage_{Stage::Closed};
    ports::FeedError error_{ports::FeedError::None};
    uint16_t dns_id_{0};
    atomic_t query_{ATOMIC_INIT(0)};
    atomic_t answer_{ATOMIC_INIT(0)};
    int socket_{-1};
    LineAssembler<kLineBytes> assembler_{};
    std::array<char, kReceiveBytes> received_{};
    size_t received_bytes_{0};
    size_t taken_bytes_{0};
};

class HttpsStream {
   public:
    static constexpr size_t kPathBytes = 192;
    static constexpr size_t kReceiveBytes = 2048;
    static constexpr uint32_t kReplyTimeoutMs = 10000;
    static constexpr uint32_t kReaderTimeoutMs = 30000;
    static constexpr uint32_t kIdleHoldMs = 30000;

    enum class Stage : uint8_t { Idle, Running, Finished, Failed, Abandoned };

    struct Room {
        k_thread_stack_t* stack;
        size_t stack_bytes;
        ByteSpan ring;
        ByteSpan receive;
    };

    Status begin(const Room& room, const char* thread_name, const char* user_agent);

    Status open(const char* host, uint16_t port, const char* path, uint32_t offset_bytes);
    Status read(ByteSpan out, size_t& out_bytes);
    void close();

    Stage stage() const { return stage_; }
    ports::FeedError error() const { return error_; }

   private:
    static constexpr size_t kRequestBytes = 512;

    struct Request {
        char host[kHostNameBytes]{};
        uint16_t port{0};
        char path[kPathBytes]{};
        uint32_t offset_bytes{0};
    };

    static void entry(void* self, void*, void*);
    static int on_headers(struct http_parser* parser);
    static int on_body(struct http_parser* parser, const char* at, size_t bytes);
    static int on_complete(struct http_parser* parser);

    void run();
    ports::FeedError fetch();
    ports::FeedError dial();
    ports::FeedError exchange(bool& heard);
    bool send_request();
    bool deliver(const uint8_t* data, size_t bytes);
    bool cancelled();
    void hang_up();

    struct k_thread thread_{};
    struct k_mutex mutex_{};
    struct k_sem wanted_{};
    struct k_sem space_{};
    struct ring_buf ring_{};
    ByteSpan receive_{};
    const char* user_agent_{nullptr};

    volatile Stage stage_{Stage::Idle};
    volatile ports::FeedError error_{ports::FeedError::None};
    Request request_{};
    uint32_t generation_{0};

    Request serving_{};
    uint32_t served_generation_{0};
    int socket_{-1};
    char dialled_host_[kHostNameBytes]{};
    uint16_t dialled_port_{0};
    struct http_parser parser_{};
    uint32_t skip_bytes_{0};
    bool complete_{false};
    bool keep_alive_{false};
    ports::FeedError refusal_{ports::FeedError::None};
};

class AdsbFiFeed : public ports::FeedTransport {
   public:
    explicit AdsbFiFeed(HttpsStream& stream) : stream_(stream) {}

    Status connect(const char* host, uint16_t port, const char* path) override;
    void disconnect() override;
    bool connected() const override { return asked_; }
    Status poll_line(char* out, size_t capacity, size_t& out_bytes) override;
    Status send_keepalive() override { return Status::Ok; }
    ports::FeedError last_error() const override { return error_; }

   private:
    HttpsStream& stream_;
    const char* answer_{nullptr};
    size_t filled_bytes_{0};
    bool asked_{false};
    ports::FeedError error_{ports::FeedError::None};
};

class UpdateServer : public ports::OtaTransport {
   public:
    static constexpr uint32_t kTaskHoldMs = 10000;

    UpdateServer(HttpsStream& stream, dfu::ReleaseTrack track) : stream_(stream), track_(track) {}

    Status check_update(const ports::ImageVersion& running, ports::UpdateManifest& out) override;
    Status fetch_not_tracked(uint32_t offset_bytes, ByteSpan out, size_t& out_bytes) override;
    Status download_chunk(const ports::UpdateManifest& manifest, uint32_t offset_bytes,
                          ByteSpan out, size_t& out_bytes) override;
    Status fetch_metar(int32_t latitude_1e7, int32_t longitude_1e7,
                       ports::MetarReport& out) override;
    Status fetch_callsigns(const uint32_t* packed_ids, size_t id_count, ports::CallsignEntry* out,
                           size_t capacity, size_t& out_count) override;

   private:
    static constexpr size_t kAnswerBytes = 2048;

    enum class Task : uint8_t { None, Manifest, Header, List, Image, Metar, Callsigns };

    bool claim(Task task, const char* path, uint32_t offset_bytes);
    void finish() { task_ = Task::None; }
    Status gather(size_t wanted_bytes, bool& gathered);
    Status read_manifest(ports::UpdateManifest& out);
    Status read_image_header(ports::UpdateManifest& out);
    Status serve(uint32_t length_bytes, ByteSpan out, size_t& out_bytes);
    const char* image_path() const;

    HttpsStream& stream_;
    dfu::ReleaseTrack track_;
    Task task_{Task::None};
    uint32_t touched_ms_{0};
    uint32_t position_bytes_{0};
    std::array<uint8_t, kAnswerBytes> answer_{};
    size_t answer_bytes_{0};
    dfu::ReleaseEntry entry_{};
};

class StationNetwork {
   public:
    Status begin(const char* callsign, const char* version);

    WifiLink& wifi() { return wifi_; }
    AprsFeed& ogn() { return ogn_; }
    AdsbFiFeed& adsbfi() { return adsbfi_; }
    UpdateServer& server() { return server_; }

   private:
    static constexpr dfu::ReleaseTrack kTrack = IS_ENABLED(CONFIG_MCUBOOT_BOOTLOADER_NO_DOWNGRADE)
                                                    ? dfu::ReleaseTrack::Production
                                                    : dfu::ReleaseTrack::Development;

    char user_agent_[32]{};
    WifiLink wifi_{};
    AprsFeed ogn_{};
    HttpsStream adsbfi_stream_{};
    HttpsStream server_stream_{};
    AdsbFiFeed adsbfi_{adsbfi_stream_};
    UpdateServer server_{server_stream_, kTrack};
};

}
#endif
#endif
