#include "products/skypost/services/link.h"

#include <algorithm>
#include <cstring>

#include "core/comms/identity_frames.h"
#include "core/comms/update_frames.h"
#include "core/dfu/update.h"
#include "core/flight/state.h"
#include "core/identity/activation.h"
#include "core/util/span.h"

namespace skyblip::skypost {

namespace {

static_assert(sizeof("activate 3F2A skyPost") - 1 <= identity::kBluetoothNameBytes,
              "the unactivated skyPost name fits");

constexpr uint64_t kStationSetKeys = (uint64_t{1} << link::kCommandKey) | link::kSkypostConfigKeys;

bool stages_prompt(link::Command command) {
    return command == link::Command::Set || command == link::Command::Dfu ||
           command == link::Command::Register;
}

const char* settings_detail(const Settings& previous, const Settings& candidate) {
    if (std::strcmp(candidate.wifi_ssid, previous.wifi_ssid) != 0) return candidate.wifi_ssid;
    if (std::strcmp(candidate.station_name, previous.station_name) != 0)
        return candidate.station_name;
    if (candidate.relay_mode != previous.relay_mode)
        return candidate.relay_mode == uplink::RelayMode::Wide ? "WIDE" : "NORMAL";
    return "Config";
}

link::WifiJoinError wire_join_error(ports::WifiJoinError error) {
    switch (error) {
        case ports::WifiJoinError::None: return link::WifiJoinError::None;
        case ports::WifiJoinError::Failed: return link::WifiJoinError::Failed;
        case ports::WifiJoinError::WrongPassword: return link::WifiJoinError::WrongPassword;
        case ports::WifiJoinError::TimedOut: return link::WifiJoinError::TimedOut;
        case ports::WifiJoinError::NotFound: return link::WifiJoinError::NotFound;
        case ports::WifiJoinError::NoAddress: return link::WifiJoinError::NoAddress;
    }
    return link::WifiJoinError::Failed;
}

}

int format_station_status(const StationSnapshot& snapshot, uint8_t* out, int capacity) {
    namespace key = link::station_status_key;
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, link::Command::StationStatus);
    writer.add_code(key::kRelay, relay_status(snapshot));
    writer.add_code(key::kPowerLevel, snapshot.power.level);
    if (snapshot.power.read) writer.add_boolean(key::kExternalPower, snapshot.power.external_power);
    if (snapshot.power.read) writer.add_boolean(key::kCharging, snapshot.power.charging);
    if (snapshot.power.percent_valid)
        writer.add_unsigned(key::kBatteryPercent, snapshot.power.percent);
    writer.add_code(key::kWifi, snapshot.feed.wifi.status);
    if (snapshot.feed.wifi.join_error != ports::WifiJoinError::None)
        writer.add_code(key::kWifiJoinError, wire_join_error(snapshot.feed.wifi.join_error));
    if (snapshot.feed.wifi_connected())
        writer.add_integer(key::kWifiRssiDbm, snapshot.feed.wifi.rssi_dbm);
    writer.add_code(key::kFeedSource, snapshot.feed.source);
    if (reads_ogn(snapshot.feed.source))
        writer.add_boolean(key::kOgnConnected, snapshot.feed.ogn_connected);
    if (reads_adsbfi(snapshot.feed.source))
        writer.add_boolean(key::kAdsbfiConnected, snapshot.feed.adsbfi_connected);
    if (snapshot.feed.last_error != ports::FeedError::None)
        writer.add_code(key::kFeedError, snapshot.feed.last_error);
    writer.add_boolean(key::kGnssFix, snapshot.gnss.fix_valid);
    writer.add_unsigned(key::kSatellites, snapshot.gnss.satellites);
    writer.add_boolean(key::kPpsLocked, snapshot.gnss.pps_locked);
    writer.add_boolean(key::kRadioHealthy, snapshot.relay.radio_healthy);
    writer.add_boolean(key::kAirtimeLeft, snapshot.relay.airtime_left);
    writer.add_unsigned(key::kAirtimePermille, snapshot.relay.airtime_permille);
    writer.add_boolean(key::kListFresh, snapshot.list.fresh);
    if (snapshot.list.age_s) writer.add_unsigned(key::kListAgeS, *snapshot.list.age_s);
    writer.add_unsigned(key::kAircraftCount,
                        static_cast<uint32_t>(std::max(0, snapshot.relay.aircraft)));
    writer.add_code(key::kUpdateStage, snapshot.update.stage);
    if (snapshot.update.stage == UpdateStage::Downloading)
        writer.add_unsigned(key::kUpdateProgressPercent, snapshot.update.progress_percent);
    if (snapshot.update.checked_s_ago)
        writer.add_unsigned(key::kUpdateCheckedSAgo, *snapshot.update.checked_s_ago);
    return writer.finish();
}

LinkService::StationStatusKey LinkService::status_key_of(const StationSnapshot& snapshot) {
    StationStatusKey key{};
    key.relay = relay_status(snapshot);
    key.power_level = snapshot.power.level;
    key.power_read = snapshot.power.read;
    key.external_power = snapshot.power.read && snapshot.power.external_power;
    key.charging = snapshot.power.read && snapshot.power.charging;
    key.percent_valid = snapshot.power.percent_valid;
    key.battery_bucket =
        snapshot.power.percent_valid
            ? static_cast<uint8_t>(snapshot.power.percent / kBatteryPushStepPercent)
            : uint8_t{0};
    key.wifi = snapshot.feed.wifi.status;
    key.wifi_join_error = snapshot.feed.wifi.join_error;
    key.feed_source = snapshot.feed.source;
    key.ogn_connected = reads_ogn(snapshot.feed.source) && snapshot.feed.ogn_connected;
    key.adsbfi_connected = reads_adsbfi(snapshot.feed.source) && snapshot.feed.adsbfi_connected;
    key.feed_error = snapshot.feed.last_error;
    key.gnss_fix = snapshot.gnss.fix_valid;
    key.pps_locked = snapshot.gnss.pps_locked;
    key.radio_healthy = snapshot.relay.radio_healthy;
    key.airtime_left = snapshot.relay.airtime_left;
    key.list_loaded = snapshot.list.loaded;
    key.list_fresh = snapshot.list.fresh;
    key.aircraft = std::max(0, snapshot.relay.aircraft);
    key.update_stage = snapshot.update.stage;
    key.update_progress_bucket =
        snapshot.update.stage == UpdateStage::Downloading
            ? static_cast<uint8_t>(snapshot.update.progress_percent / kDownloadPushStepPercent)
            : uint8_t{0};
    key.update_checked = snapshot.update.checked_s_ago.has_value();
    return key;
}

void LinkService::begin(uint32_t now_ms) {
    channel_.tick(now_ms);
    forget_holder();
    close_upload_window();
    landing_.reset();
    last_status_.reset();
    status_push_due_ = false;
    advertised_ = false;
    advertise_asked_ = false;
    advertise(now_ms);
}

void LinkService::refresh_advertising(uint32_t now_ms) {
    advertised_ = false;
    advertise_asked_ = false;
    advertise(now_ms);
}

void LinkService::advertise(uint32_t now_ms) {
    if (advertised_) return;
    if (advertise_asked_ && now_ms - advertise_asked_ms_ < kAdvertiseRetryPeriodMs) return;
    advertise_asked_ = true;
    advertise_asked_ms_ = now_ms;
    char name[identity::kBluetoothNameBytes + 1]{};
    (void)identity::bluetooth_name(name, static_cast<int>(sizeof(name)), kProductName,
                                   activation_.unit().activation(), "skyPost");
    advertised_ = link_.advertise_as(name) == Status::Ok;
}

void LinkService::resume_replies(uint32_t now_ms) {
    const events::Peer holder = channel_.claim().peer();
    if (channel_.release_departed_holder()) {
        activation_.forget(holder);
        forget_holder();
    }
    channel_.resume(now_ms);
}

void LinkService::tick(uint32_t now_ms) {
    advertise(now_ms);
    if (awaits_landing()) {
        if (!channel_.replying()) install_received_image();
    } else if (upload_window_open_ && now_ms - upload_window_opened_ms_ >= kUploadWindowMs) {
        close_upload_window();
        refusal_owed_ = link::Reason::WindowClosed;
    }
    if (prompt_ != PromptKind::None && now_ms - prompt_since_ms_ >= kPromptCeilingMs) {
        if (prompt_ == PromptKind::Update) close_upload_window();
        clear_prompt();
        refusal_owed_ = link::Reason::Expired;
    }
    if (refusal_owed_ && !channel_.replying()) {
        channel_.acknowledge(false, refusal_owed_);
        refusal_owed_.reset();
    }
}

void LinkService::notify_status(uint32_t now_ms) {
    channel_.tick(now_ms);
    const StationStatusKey current = status_key_of(snapshot_);
    if (!link_up()) {
        last_status_ = current;
        status_push_due_ = false;
        return;
    }
    if (!last_status_) {
        last_status_ = current;
        return;
    }
    if (current != *last_status_) status_push_due_ = true;
    if (!status_push_due_) return;
    if (channel_.replying() || refusal_owed_ || awaits_landing()) return;
    const int limit = std::min(comms::kSmallestSupportedPayloadBytes, channel_.payload_bytes());
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes = format_station_status(snapshot_, frame, limit);
    if (bytes <= 0) {
        last_status_ = current;
        status_push_due_ = false;
        return;
    }
    status_push_due_ = channel_.broadcast(frame, bytes) == Status::WouldBlock;
    if (!status_push_due_) last_status_ = current;
}

void LinkService::forget_holder() {
    clear_prompt();
    refused_on_device_ = false;
    refusal_owed_.reset();
    if (!awaits_landing()) close_upload_window();
}

void LinkService::on_link_up(const events::LinkUp& event) {
    if (update_.image_state() != dfu::ImageState::Confirmed) {
        uint8_t frame[comms::kSmallestSupportedPayloadBytes];
        const int bytes = format_update(frame, static_cast<int>(sizeof(frame)));
        if (bytes > 0)
            (void)channel_.deliver(events::Peer{event.session_id, event.connection}, frame, bytes);
    }
}

void LinkService::on_link_down(const events::LinkDown& event) {
    const events::Peer peer{event.session_id, event.connection};
    activation_.forget(peer);
    if (channel_.disconnect(peer)) forget_holder();
}

void LinkService::on_rx(const events::RxFrame& frame, uint32_t now_ms) {
    channel_.tick(now_ms);
    if (frame.endpoint != events::Endpoint::Config) return;
    const events::Peer peer = events::peer_of(frame);
    const cbor::Reader reader(ConstByteSpan(frame.data.data(), frame.bytes));
    if (!reader.valid()) {
        if (channel_.admit(peer)) channel_.acknowledge(false, link::Reason::Invalid);
        return;
    }
    const Result<uint32_t> code = reader.read_unsigned(link::kCommandKey);
    if (code.ok() && code.value() == static_cast<uint32_t>(link::Command::Identity)) {
        if (!reader.keys_within(link::host_keys(link::Command::Identity))) {
            channel_.acknowledge_to(peer, false, link::Reason::Invalid);
            return;
        }
        handle_identity(peer);
        return;
    }
    if (!channel_.admit(peer)) return;
    if (!code.ok()) {
        channel_.acknowledge(false, link::Reason::NoCommand);
        return;
    }
    if (code.value() > UINT8_MAX) {
        channel_.acknowledge(false, link::Reason::UnknownCommand);
        return;
    }
    const auto command = static_cast<link::Command>(code.value());
    if (!answers(command)) {
        channel_.acknowledge(false, link::Reason::UnknownCommand);
        return;
    }
    const uint64_t allowed_keys =
        command == link::Command::Set ? kStationSetKeys : link::host_keys(command);
    if (!reader.keys_within(allowed_keys)) {
        channel_.acknowledge(false, link::Reason::Invalid);
        return;
    }
    if (stages_prompt(command) && prompt_refused()) return;
    switch (command) {
        case link::Command::Get: handle_get(); return;
        case link::Command::Defaults: handle_defaults(); return;
        case link::Command::Status: handle_status(); return;
        case link::Command::StationStatus: handle_station_status(); return;
        case link::Command::Update: handle_update(); return;
        case link::Command::InstallReport: handle_install_report(); return;
        case link::Command::Set: handle_set(frame, reader); return;
        case link::Command::Dfu: handle_dfu(reader); return;
        case link::Command::Challenge: handle_challenge(); return;
        case link::Command::Register: handle_register(reader); return;
        case link::Command::Unlock: handle_unlock(reader); return;
        case link::Command::Attest: handle_attest(reader); return;
        default: return;
    }
}

void LinkService::confirm() {
    const PromptKind active = prompt_;
    if (active == PromptKind::None) return;
    const Settings staged = pending_set_;
    clear_prompt();
    switch (active) {
        case PromptKind::Settings: apply_set(staged); return;
        case PromptKind::Register: complete_register(); return;
        case PromptKind::Update:
            if (!power_.may_update()) {
                close_upload_window();
                channel_.acknowledge(false, link::Reason::LowPower);
                return;
            }
            open_upload_window(channel_.now_ms());
            channel_.acknowledge(true, link::Reason::Dfu);
            return;
        case PromptKind::None: return;
    }
}

void LinkService::cancel() {
    if (prompt_ == PromptKind::None) return;
    clear_prompt();
    close_upload_window();
    refused_on_device_ = true;
    refusal_owed_ = link::Reason::Cancelled;
}

bool LinkService::prompt_refused() {
    if (prompt_ != PromptKind::None) {
        channel_.acknowledge(false, link::Reason::PromptPending);
        return true;
    }
    if (refused_on_device_) {
        channel_.acknowledge(false, link::Reason::RefusedOnDevice);
        return true;
    }
    return false;
}

bool LinkService::answers(link::Command command) {
    switch (command) {
        case link::Command::Get:
        case link::Command::Defaults:
        case link::Command::Status:
        case link::Command::StationStatus:
        case link::Command::Update:
        case link::Command::InstallReport:
        case link::Command::Set:
        case link::Command::Dfu:
        case link::Command::Challenge:
        case link::Command::Register:
        case link::Command::Unlock:
        case link::Command::Attest:
        case link::Command::Identity: return true;
        default: return false;
    }
}

void LinkService::stage(PromptKind kind, link::Reason reason, const char* detail) {
    prompt_ = kind;
    prompts_staged_++;
    prompt_since_ms_ = channel_.now_ms();
    prompt_detail_[0] = '\0';
    if (detail != nullptr) {
        const size_t length = std::min(std::strlen(detail), sizeof(prompt_detail_) - 1);
        std::memcpy(prompt_detail_, detail, length);
        prompt_detail_[length] = '\0';
    }
    channel_.acknowledge_pending(reason);
}

void LinkService::clear_prompt() {
    prompt_ = PromptKind::None;
    prompt_detail_[0] = '\0';
    pending_set_ = Settings{};
}

void LinkService::open_upload_window(uint32_t now_ms) {
    approved_version_ = requested_version_;
    upload_peer_ = channel_.claim().peer();
    upload_window_open_ = true;
    upload_window_opened_ms_ = now_ms;
    landing_.reset();
    dfu_.forget_upload();
    dfu_.publish_approved_version(approved_version_);
    dfu_.publish_upload_allowed(true);
}

void LinkService::close_upload_gate() {
    upload_window_open_ = false;
    dfu_.publish_upload_allowed(false);
}

void LinkService::close_upload_window() {
    close_upload_gate();
    update_.release_staging();
}

void LinkService::handle_identity(const events::Peer& peer) {
    IdentityReply fields{};
    if (!is_ok(activation_.identity(fields))) {
        channel_.acknowledge_to(peer, false, link::Reason::NoVersion);
        return;
    }
    const int limit = std::min(kIdentityFrameBytes, channel_.payload_bytes_to(peer.session_id));
    uint8_t frame[kIdentityFrameBytes];
    const int bytes = comms::encode_identity(fields, frame, limit);
    if (bytes <= 0) {
        channel_.acknowledge_to(peer, false, link::Reason::SmallMtu);
        return;
    }
    if (channel_.deliver(peer, frame, bytes) == Status::OutOfRange)
        channel_.acknowledge_to(peer, false, link::Reason::SmallMtu);
}

void LinkService::handle_get() {
    const int limit =
        std::min(kConfigFrameBytes, channel_.payload_bytes_to(channel_.claim().holder()));
    uint8_t frame[kConfigFrameBytes];
    const int bytes =
        format_settings(link::Command::Config, settings_, activation_.address(), frame, limit);
    if (bytes <= 0) {
        channel_.refuse_too_wide();
        return;
    }
    (void)channel_.reply(frame, bytes);
}

void LinkService::handle_defaults() {
    const Settings defaults{};
    const int limit = std::min(comms::kSmallestSupportedPayloadBytes,
                               channel_.payload_bytes_to(channel_.claim().holder()));
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes =
        format_settings(link::Command::Defaults, defaults, std::nullopt, frame, limit);
    if (bytes <= 0) {
        channel_.refuse_too_wide();
        return;
    }
    (void)channel_.reply(frame, bytes);
}

void LinkService::handle_status() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    cbor::Writer writer(frame, static_cast<int>(sizeof(frame)));
    const PowerState& power = power_.state();
    writer.add_code(link::kCommandKey, link::Command::Status);
    writer.add_code(link::status_key::kFlight, flight::FlightState::Ground);
    writer.add_boolean(link::status_key::kUpload, upload_allowed());
    if (power.percent_valid) writer.add_unsigned(link::status_key::kBatteryPercent, power.percent);
    writer.add_boolean(link::status_key::kCharging, power.charging);
    writer.add_code(link::status_key::kPowerLevel, power.level);
    writer.add_boolean(link::status_key::kWentDarkFlat, power.battery_flat);
    (void)channel_.reply(frame, writer.finish());
}

void LinkService::handle_station_status() {
    const int limit = std::min(comms::kSmallestSupportedPayloadBytes,
                               channel_.payload_bytes_to(channel_.claim().holder()));
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes = format_station_status(snapshot_, frame, limit);
    if (bytes <= 0) {
        channel_.refuse_too_wide();
        return;
    }
    const Status sent = channel_.reply(frame, bytes);
    if (is_ok(sent) || sent == Status::WouldBlock) {
        last_status_ = status_key_of(snapshot_);
        status_push_due_ = false;
    }
}

void LinkService::handle_update() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    (void)channel_.reply(frame, format_update(frame, static_cast<int>(sizeof(frame))));
}

void LinkService::handle_install_report() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const dfu::InstallReport* report =
        update_.install_report() ? &*update_.install_report() : nullptr;
    const dfu::Landing* landing = landing_ ? &*landing_ : nullptr;
    (void)channel_.reply(frame, comms::encode_install_report(report, landing, frame,
                                                             static_cast<int>(sizeof(frame))));
}

void LinkService::handle_set(const events::RxFrame& frame, const cbor::Reader& reader) {
    const int peer_mtu = channel_.payload_bytes_to(channel_.claim().holder());
    if (frame.bytes > peer_mtu) {
        channel_.refuse_too_wide();
        return;
    }
    if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
        return;
    }
    Settings candidate{};
    link::Reason refusal = link::Reason::Invalid;
    if (!parse_settings(reader, settings_, candidate, refusal)) {
        channel_.acknowledge(false, refusal);
        return;
    }
    uint8_t probe[kConfigFrameBytes];
    const int limit = std::min(kConfigFrameBytes, peer_mtu);
    if (format_settings(link::Command::Config, candidate, activation_.address(), probe, limit) <=
        0) {
        channel_.refuse_too_wide();
        return;
    }
    if (is_usb(channel_.claim().peer())) {
        apply_set(candidate);
        return;
    }
    pending_set_ = candidate;
    stage(PromptKind::Settings, link::Reason::Confirm, settings_detail(settings_, candidate));
}

void LinkService::apply_set(const Settings& candidate) {
    if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
        return;
    }
    if (!key_value_.ready()) {
        channel_.acknowledge(false, link::Reason::Flash);
        return;
    }
    uint8_t blob[kSettingsBlobBytes];
    const size_t bytes = to_blob(candidate, blob, sizeof(blob));
    if (bytes == 0) {
        channel_.acknowledge(false, link::Reason::Invalid);
        return;
    }
    const Settings previous = settings_;
    if (!control_.apply_settings(candidate)) {
        channel_.acknowledge(false, link::Reason::Invalid);
        return;
    }
    if (!is_ok(key_value_.write(kSettingsKey, blob, bytes))) {
        (void)control_.apply_settings(previous);
        channel_.acknowledge(false, link::Reason::Flash);
        return;
    }
    channel_.acknowledge(true);
}

void LinkService::handle_dfu(const cbor::Reader& reader) {
    char text[dfu::kVersionTextBytes]{};
    ports::ImageVersion version{};
    if (!is_ok(reader.read_text(link::dfu_key::kVersion, text, static_cast<int>(sizeof(text)))) ||
        !dfu::parse_version(text, version)) {
        channel_.acknowledge(false, link::Reason::NoVersion);
        return;
    }
    if (awaits_landing() || !update_.reserve_staging()) {
        channel_.acknowledge(false, link::Reason::Busy);
        return;
    }
    const std::optional<link::Reason> refusal = dfu_refusal(version);
    if (refusal) {
        if (!upload_window_open_) update_.release_staging();
        channel_.acknowledge(false, refusal);
        return;
    }
    requested_version_ = version;
    if (is_usb(channel_.claim().peer())) {
        open_upload_window(channel_.now_ms());
        channel_.acknowledge(true, link::Reason::Dfu);
        return;
    }
    close_upload_gate();
    stage(PromptKind::Update, link::Reason::ConfirmDfu, text);
}

std::optional<link::Reason> LinkService::dfu_refusal(const ports::ImageVersion& version) const {
    ports::ImageVersion running{};
    if (dfu_.running_version(running) &&
        dfu::version_refusal(running, version, !dfu_.release_build()) != nullptr)
        return link::Reason::Older;
    if (!power_.may_update()) return link::Reason::LowPower;
    return std::nullopt;
}

void LinkService::handle_challenge() {
    ChallengeReply fields{};
    if (!is_ok(activation_.challenge(channel_.claim().peer(), channel_.now_ms(), fields))) {
        channel_.acknowledge(false, link::Reason::Keyless);
        return;
    }
    uint8_t frame[comms::IdentityLink::kChallengeFrameBytes];
    const int bytes = comms::encode_challenge(fields, frame, static_cast<int>(sizeof(frame)));
    (void)channel_.reply(frame, bytes);
}

void LinkService::handle_register(const cbor::Reader& reader) {
    if (channel_.payload_bytes_to(channel_.claim().holder()) <
        comms::IdentityLink::kRegistrationFrameBytes) {
        channel_.refuse_too_wide();
        return;
    }
    identity::Nonce server_nonce{};
    crypto::Ed25519::Signature signature{};
    if (!comms::decode_register(reader, server_nonce, signature)) {
        channel_.acknowledge(false, link::Reason::BadSignature);
        return;
    }
    const Status verified = activation_.verify_register(channel_.claim().peer(), channel_.now_ms(),
                                                        server_nonce, signature);
    if (!is_ok(verified)) {
        const link::Reason reason = verified == Status::Down
                                        ? link::Reason::Keyless
                                        : (verified == Status::Mismatch ? link::Reason::BadSignature
                                                                        : link::Reason::NoSession);
        channel_.acknowledge(false, reason);
        return;
    }
    if (is_usb(channel_.claim().peer())) {
        complete_register();
        return;
    }
    stage(PromptKind::Register, link::Reason::ConfirmRegister, "skyblip.eu");
}

void LinkService::complete_register() {
    RegistrationReply fields{};
    const Status status =
        activation_.complete_register(channel_.claim().peer(), channel_.now_ms(), fields);
    if (!is_ok(status)) {
        channel_.acknowledge(
            false, status == Status::Down ? link::Reason::Keyless : link::Reason::NoSession);
        return;
    }
    uint8_t frame[comms::IdentityLink::kRegistrationFrameBytes];
    const int bytes = comms::encode_registration(fields, frame, static_cast<int>(sizeof(frame)));
    (void)channel_.reply(frame, bytes);
}

void LinkService::handle_unlock(const cbor::Reader& reader) {
    const events::Peer peer = channel_.claim().peer();
    if (!activation_.live(peer, channel_.now_ms())) {
        activation_.close_session();
        channel_.acknowledge(false, link::Reason::NoSession);
        return;
    }
    if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
        return;
    }
    uint16_t serial = 0;
    crypto::Ed25519::Signature signature{};
    if (!comms::decode_unlock(reader, serial, signature)) {
        activation_.close_session();
        channel_.acknowledge(false, link::Reason::BadSignature);
        return;
    }
    const std::optional<uint16_t> before = activation_.serial();
    const Status status = activation_.unlock(peer, channel_.now_ms(), serial, signature);
    if (!is_ok(status)) {
        channel_.acknowledge(
            false, status == Status::Mismatch ? link::Reason::BadSignature : link::Reason::Flash);
        return;
    }
    if (activation_.serial() != before) {
        control_.on_activated();
        refresh_advertising(channel_.now_ms());
    }
    channel_.acknowledge(true, link::Reason::Unlock);
}

void LinkService::handle_attest(const cbor::Reader& reader) {
    if (channel_.payload_bytes_to(channel_.claim().holder()) <
        comms::IdentityLink::kAttestationFrameBytes) {
        channel_.refuse_too_wide();
        return;
    }
    identity::Nonce server_nonce{};
    if (!comms::decode_attest(reader, server_nonce)) {
        channel_.acknowledge(false, link::Reason::Invalid);
        return;
    }
    AttestationReply fields{};
    if (!is_ok(activation_.attest(server_nonce, fields))) {
        channel_.acknowledge(false, link::Reason::Keyless);
        return;
    }
    uint8_t frame[comms::IdentityLink::kAttestationFrameBytes];
    const int bytes = comms::encode_attestation(fields, frame, static_cast<int>(sizeof(frame)));
    (void)channel_.reply(frame, bytes);
}

void LinkService::install_received_image() {
    close_upload_gate();
    ports::ImageVersion staged{};
    if (!dfu_.staged_version(staged)) {
        refuse_landing(link::Reason::NothingStaged);
    } else if (staged != approved_version_) {
        refuse_landing(link::Reason::NotApproved);
    } else if (!dfu::staged_trusted(dfu_)) {
        refuse_landing(link::Reason::WrongKey);
    } else if (!power_.may_update()) {
        channel_.acknowledge_to(upload_peer_, false, link::Reason::LowPower);
    } else if (!update_.install_staged(staged)) {
        channel_.acknowledge_to(upload_peer_, false, link::Reason::Flash);
    } else {
        channel_.acknowledge_to(upload_peer_, true, link::Reason::Install);
    }
    if (!update_.reboot_requested()) update_.release_staging();
}

void LinkService::refuse_landing(link::Reason reason) {
    landing_ = dfu::landing_of(dfu_);
    channel_.acknowledge_to(upload_peer_, false, reason);
}

int LinkService::format_update(uint8_t* out, int capacity) const {
    comms::UpdateFrame fields{};
    fields.image_state = update_.image_state();
    fields.record = update_.update_record() ? &*update_.update_record() : nullptr;
    fields.swap_powered = power_.may_update();
    fields.dfu = &dfu_;
    return comms::encode_update(fields, out, capacity);
}

}
