#include "products/skypost/services/link.h"

#include <algorithm>
#include <cstring>

#include "core/comms/identity_frames.h"
#include "core/dfu/update.h"
#include "core/flight/state.h"
#include "core/identity/activation.h"
#include "core/util/format.h"
#include "core/util/span.h"

namespace skyblip::skypost {

namespace {

static_assert(sizeof("activate 3F2A skyPost") - 1 <= identity::kBluetoothNameBytes,
              "the unactivated skyPost name fits");

int format_bluetooth_name(char* out, int capacity, const char* product,
                          const identity::Activation& activation) {
    if (activation.activated()) return identity::bluetooth_name(out, capacity, product, activation);
    char name[identity::kBluetoothNameBytes + 1];
    int written = format_string(name, "activate ");
    written += format_hex(name + written, activation.bluetooth_tag, 4);
    written += format_string(name + written, " skyPost");
    if (written >= capacity) written = capacity - 1;
    std::memcpy(out, name, static_cast<size_t>(written));
    out[written] = '\0';
    return written;
}

constexpr uint64_t kStationSetKeys =
    (uint64_t{1} << link::kCommandKey) | (uint64_t{1} << link::set_key::kStationName) |
    (uint64_t{1} << link::set_key::kWifiSsid) | (uint64_t{1} << link::set_key::kWifiPassphrase) |
    (uint64_t{1} << link::set_key::kRelayMode) | (uint64_t{1} << link::set_key::kFeedSource) |
    (uint64_t{1} << link::set_key::kOgnHost) | (uint64_t{1} << link::set_key::kOgnPort) |
    (uint64_t{1} << link::set_key::kAdsbfiHost) | (uint64_t{1} << link::set_key::kAdsbfiPort) |
    (uint64_t{1} << link::set_key::kAntennaGainCentiDbd) |
    (uint64_t{1} << link::set_key::kCableLossCentiDb);

template <size_t Capacity>
bool read_optional_text(const cbor::Reader& frame, uint32_t key, char (&out)[Capacity],
                        bool& present, link::Reason& refusal) {
    char buffer[Capacity]{};
    const Status status = frame.read_text(key, buffer, static_cast<int>(Capacity));
    if (status == Status::NotFound) {
        present = false;
        return true;
    }
    if (!is_ok(status)) {
        refusal = status == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
        return false;
    }
    std::memcpy(out, buffer, Capacity);
    present = true;
    return true;
}

bool read_optional_u16(const cbor::Reader& frame, uint32_t key, uint16_t& out,
                       link::Reason& refusal) {
    const Result<uint32_t> value = frame.read_unsigned(key);
    if (value.status() == Status::NotFound) return true;
    if (!value.ok()) {
        refusal =
            value.status() == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
        return false;
    }
    if (value.value() > UINT16_MAX) {
        refusal = link::Reason::OutOfRange;
        return false;
    }
    out = static_cast<uint16_t>(value.value());
    return true;
}

bool read_optional_i16(const cbor::Reader& frame, uint32_t key, int16_t& out,
                       link::Reason& refusal) {
    const Result<int32_t> value = frame.read_integer(key);
    if (value.status() == Status::NotFound) return true;
    if (!value.ok()) {
        refusal =
            value.status() == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
        return false;
    }
    if (value.value() < INT16_MIN || value.value() > INT16_MAX) {
        refusal = link::Reason::OutOfRange;
        return false;
    }
    out = static_cast<int16_t>(value.value());
    return true;
}

bool stages_prompt(link::Command command) {
    return command == link::Command::Set || command == link::Command::Dfu ||
           command == link::Command::Register;
}

}

void LinkService::begin(uint32_t now_ms) {
    channel_.tick(now_ms);
    clear_prompt();
    close_upload_window();
    landing_.reset();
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
    (void)format_bluetooth_name(name, static_cast<int>(sizeof(name)), kProductName,
                                activation_.unit().activation());
    advertised_ = link_.advertise_as(name) == Status::Ok;
}

void LinkService::tick(uint32_t now_ms) {
    channel_.resume(now_ms);
    advertise(now_ms);
    if (channel_.release_departed_holder()) {
        clear_prompt();
        if (!dfu_.upload_finished()) close_upload_window();
        window_closed_owed_ = false;
    }
    if (upload_window_open_ && dfu_.upload_finished()) {
        install_received_image();
    } else if (upload_window_open_ && now_ms - upload_window_opened_ms_ >= kUploadWindowMs) {
        close_upload_window();
        window_closed_owed_ = true;
    }
    if (window_closed_owed_ && !channel_.replying()) {
        window_closed_owed_ = false;
        channel_.acknowledge(false, link::Reason::WindowClosed);
    }
    if (prompt_ != PromptKind::None && now_ms - prompt_since_ms_ >= kPromptCeilingMs) {
        clear_prompt();
        channel_.acknowledge(false, link::Reason::Expired);
    }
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
    if (channel_.disconnect(peer)) {
        clear_prompt();
        if (!dfu_.upload_finished()) close_upload_window();
        window_closed_owed_ = false;
    }
}

void LinkService::on_rx(const events::RxFrame& frame) {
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
    if (stages_prompt(command) && prompt_ != PromptKind::None) {
        channel_.acknowledge(false, link::Reason::PromptPending);
        return;
    }
    switch (command) {
        case link::Command::Get: handle_get(); return;
        case link::Command::Defaults: handle_defaults(); return;
        case link::Command::Status: handle_status(); return;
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
    const uint16_t set_bytes = pending_set_bytes_;
    clear_prompt();
    switch (active) {
        case PromptKind::Settings: {
            const cbor::Reader reader(ConstByteSpan(pending_set_frame_, set_bytes));
            apply_set(reader);
            return;
        }
        case PromptKind::Register: complete_register(); return;
        case PromptKind::Update:
            if (!power_.may_write_settings()) {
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
    channel_.acknowledge(false, link::Reason::Cancelled);
}

bool LinkService::answers(link::Command command) {
    switch (command) {
        case link::Command::Get:
        case link::Command::Defaults:
        case link::Command::Status:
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
    pending_set_bytes_ = 0;
}

void LinkService::open_upload_window(uint32_t now_ms) {
    approved_version_ = requested_version_;
    upload_window_open_ = true;
    upload_window_opened_ms_ = now_ms;
    landing_.reset();
    dfu_.forget_upload();
    dfu_.publish_approved_version(approved_version_);
    dfu_.publish_upload_allowed(true);
    update_.set_local_upload_active(true);
}

void LinkService::close_upload_window() {
    upload_window_open_ = false;
    dfu_.publish_upload_allowed(false);
    update_.set_local_upload_active(false);
}

void LinkService::handle_identity(const events::Peer& peer) {
    IdentityReply fields{};
    if (!is_ok(activation_.identity(fields))) {
        channel_.acknowledge_to(peer, false, link::Reason::NoVersion);
        return;
    }
    uint8_t frame[comms::IdentityLink::kIdentityFrameBytes];
    const int bytes = comms::encode_identity(fields, frame, static_cast<int>(sizeof(frame)));
    if (channel_.deliver(peer, frame, bytes) == Status::OutOfRange && bytes > 0)
        channel_.acknowledge_to(peer, false, link::Reason::SmallMtu);
}

void LinkService::handle_get() {
    uint8_t frame[kConfigFrameBytes];
    const int bytes = format_settings(link::Command::Config, settings_, true, frame,
                                      static_cast<int>(sizeof(frame)));
    if (bytes <= 0) {
        channel_.refuse_too_wide();
        return;
    }
    (void)channel_.reply(frame, bytes);
}

void LinkService::handle_defaults() {
    const Settings defaults{};
    uint8_t frame[kConfigFrameBytes];
    const int bytes = format_settings(link::Command::Defaults, defaults, false, frame,
                                      static_cast<int>(sizeof(frame)));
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

void LinkService::handle_update() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    (void)channel_.reply(frame, format_update(frame, static_cast<int>(sizeof(frame))));
}

void LinkService::handle_install_report() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    cbor::Writer writer(frame, static_cast<int>(sizeof(frame)));
    writer.add_code(link::kCommandKey, link::Command::InstallReport);
    if (const std::optional<dfu::InstallReport>& held = update_.install_report()) {
        const dfu::InstallReport& report = *held;
        writer.add_code(link::install_report_key::kCheck, report.request.check);
        writer.add_code(link::install_report_key::kSwap, report.request.swap);
        writer.add_integer(link::install_report_key::kRequestError, report.request.error);
        writer.add_unsigned(link::install_report_key::kBoots, report.boots);
        writer.add_unsigned(link::install_report_key::kProbationBoots, report.probation_boots);
        writer.add_code(link::install_report_key::kProof, report.proof);
        writer.add_code(link::install_report_key::kReset, report.reset);
    }
    if (landing_) {
        writer.add_code(link::install_report_key::kLandedCheck, landing_->check);
        if (landing_->staged_key)
            writer.add_bytes(link::install_report_key::kStagedKey,
                             ConstByteSpan(landing_->staged_key->data(),
                                           link::install_report_bytes::kStagedKey));
    }
    (void)channel_.reply(frame, writer.finish());
}

bool LinkService::parse_settings(const cbor::Reader& frame, Settings& out,
                                 link::Reason& refusal) const {
    Settings candidate = settings_;
    bool dummy = false;
    bool ssid_set = false;
    bool passphrase_set = false;
    if (!read_optional_text(frame, link::set_key::kStationName, candidate.station_name, dummy,
                            refusal) ||
        !read_optional_text(frame, link::set_key::kWifiSsid, candidate.wifi_ssid, ssid_set,
                            refusal) ||
        !read_optional_text(frame, link::set_key::kWifiPassphrase, candidate.wifi_passphrase,
                            passphrase_set, refusal) ||
        !read_optional_text(frame, link::set_key::kOgnHost, candidate.ogn_host, dummy, refusal) ||
        !read_optional_text(frame, link::set_key::kAdsbfiHost, candidate.adsbfi_host, dummy,
                            refusal))
        return false;
    if (ssid_set && candidate.wifi_ssid[0] == '\0' && !passphrase_set)
        candidate.wifi_passphrase[0] = '\0';

    const Result<uint32_t> relay_mode = frame.read_unsigned(link::set_key::kRelayMode);
    if (relay_mode.status() != Status::NotFound) {
        if (!relay_mode.ok()) {
            refusal = link::Reason::Invalid;
            return false;
        }
        if (relay_mode.value() > static_cast<uint32_t>(uplink::RelayMode::Wide)) {
            refusal = link::Reason::OutOfRange;
            return false;
        }
        candidate.relay_mode = static_cast<uplink::RelayMode>(relay_mode.value());
    }

    const Result<uint32_t> feed_source = frame.read_unsigned(link::set_key::kFeedSource);
    if (feed_source.status() != Status::NotFound) {
        if (!feed_source.ok()) {
            refusal = link::Reason::Invalid;
            return false;
        }
        if (feed_source.value() > static_cast<uint32_t>(FeedSource::Both)) {
            refusal = link::Reason::OutOfRange;
            return false;
        }
        candidate.feed_source = static_cast<FeedSource>(feed_source.value());
    }

    if (!read_optional_u16(frame, link::set_key::kOgnPort, candidate.ogn_port, refusal) ||
        !read_optional_u16(frame, link::set_key::kAdsbfiPort, candidate.adsbfi_port, refusal) ||
        !read_optional_i16(frame, link::set_key::kAntennaGainCentiDbd,
                           candidate.antenna_gain_centi_dbd, refusal) ||
        !read_optional_i16(frame, link::set_key::kCableLossCentiDb, candidate.cable_loss_centi_db,
                           refusal))
        return false;

    if (!valid(candidate)) {
        refusal = valid_wifi(candidate) && valid_feeds(candidate) ? link::Reason::OutOfRange
                                                                  : link::Reason::Invalid;
        return false;
    }
    out = candidate;
    return true;
}

void LinkService::handle_set(const events::RxFrame& frame, const cbor::Reader& reader) {
    if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
        return;
    }
    Settings candidate{};
    link::Reason refusal = link::Reason::Invalid;
    if (!parse_settings(reader, candidate, refusal)) {
        channel_.acknowledge(false, refusal);
        return;
    }
    if (is_usb(channel_.claim().peer())) {
        apply_set(reader);
        return;
    }
    pending_set_bytes_ = frame.bytes;
    std::memcpy(pending_set_frame_, frame.data.data(), frame.bytes);
    const char* detail =
        std::strcmp(candidate.wifi_ssid, settings_.wifi_ssid) != 0
            ? candidate.wifi_ssid
            : (std::strcmp(candidate.station_name, settings_.station_name) != 0
                   ? candidate.station_name
                   : (candidate.relay_mode != settings_.relay_mode
                          ? (candidate.relay_mode == uplink::RelayMode::Wide ? "WIDE" : "NORMAL")
                          : "Config"));
    stage(PromptKind::Settings, link::Reason::Confirm, detail);
}

void LinkService::apply_set(const cbor::Reader& reader) {
    if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
        return;
    }
    Settings candidate{};
    link::Reason refusal = link::Reason::Invalid;
    if (!parse_settings(reader, candidate, refusal)) {
        channel_.acknowledge(false, refusal);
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
    ports::ImageVersion running{};
    if (dfu_.running_version(running) &&
        dfu::version_refusal(running, version, dfu_.downgrade_allowed()) != nullptr) {
        channel_.acknowledge(false, link::Reason::Older);
        return;
    }
    if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
        return;
    }
    requested_version_ = version;
    if (is_usb(channel_.claim().peer())) {
        open_upload_window(channel_.now_ms());
        channel_.acknowledge(true, link::Reason::Dfu);
        return;
    }
    stage(PromptKind::Update, link::Reason::ConfirmDfu, text);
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
    close_upload_window();
    ports::ImageVersion staged{};
    if (!dfu_.staged_version(staged)) {
        refuse_landing(link::Reason::NothingStaged);
    } else if (staged != approved_version_) {
        refuse_landing(link::Reason::NotApproved);
    } else if (!signed_by_trusted_key()) {
        refuse_landing(link::Reason::WrongKey);
    } else if (!power_.may_write_settings()) {
        channel_.acknowledge(false, link::Reason::LowPower);
    } else if (!update_.install_staged(staged)) {
        channel_.acknowledge(false, link::Reason::Flash);
    } else {
        channel_.acknowledge(true, link::Reason::Install);
    }
}

void LinkService::refuse_landing(link::Reason reason) {
    dfu::Landing landing{dfu_.check_staged()};
    ports::SigningKeyHash key{};
    if (dfu_.staged_key(key)) landing.staged_key = key;
    landing_ = landing;
    channel_.acknowledge(false, reason);
}

bool LinkService::signed_by_trusted_key() const {
    ports::SigningKeyHash signer{};
    ports::BootloaderKeys bootloader{};
    if (dfu_.bootloader_keys(bootloader))
        return dfu_.staged_key(signer) && bootloader.trusts(signer);
    ports::SigningKeyHash trusted{};
    if (!dfu_.running_key(trusted)) return true;
    return dfu_.staged_key(signer) && signer == trusted;
}

int LinkService::format_settings(link::Command command, const Settings& values,
                                 bool include_address, uint8_t* out, int capacity) const {
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, command);
    if (include_address) {
        if (const settings::AirAddress address = activation_.address())
            writer.add_unsigned(link::config_key::kAddress, *address);
    }
    writer.add_text(link::config_key::kStationName, values.station_name);
    writer.add_text(link::config_key::kWifiSsid, values.wifi_ssid);
    writer.add_code(link::config_key::kRelayMode, values.relay_mode);
    writer.add_code(link::config_key::kFeedSource, values.feed_source);
    writer.add_text(link::config_key::kOgnHost, values.ogn_host);
    writer.add_unsigned(link::config_key::kOgnPort, values.ogn_port);
    writer.add_text(link::config_key::kAdsbfiHost, values.adsbfi_host);
    writer.add_unsigned(link::config_key::kAdsbfiPort, values.adsbfi_port);
    writer.add_integer(link::config_key::kAntennaGainCentiDbd, values.antenna_gain_centi_dbd);
    writer.add_integer(link::config_key::kCableLossCentiDb, values.cable_loss_centi_db);
    return writer.finish();
}

int LinkService::format_update(uint8_t* out, int capacity) const {
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, link::Command::Update);
    const dfu::ImageState state = update_.image_state();
    writer.add_code(link::update_key::kImage, state);
    if (state != dfu::ImageState::Confirmed && update_.update_record()) {
        char from[dfu::kVersionTextBytes]{};
        char to[dfu::kVersionTextBytes]{};
        (void)dfu::format_version(update_.update_record()->from, from, sizeof(from));
        (void)dfu::format_version(update_.update_record()->to, to, sizeof(to));
        writer.add_text(link::update_key::kFrom, from);
        writer.add_text(link::update_key::kTo, to);
    }
    writer.add_boolean(link::update_key::kSwapPowered, power_.may_write_settings());
    writer.add_code(link::update_key::kImu, dfu::HubImage::None);
    if (dfu_.downgrade_allowed()) writer.add_boolean(link::update_key::kDowngrade, true);
    ports::SigningKeyHash trusted{};
    if (dfu_.running_key(trusted))
        writer.add_bytes(link::update_key::kKey,
                         ConstByteSpan(trusted.data(), link::update_bytes::kKey));
    ports::BootloaderKeys bootloader{};
    if (dfu_.bootloader_keys(bootloader)) {
        uint8_t ids[ports::BootloaderKeys::kCapacity * link::update_bytes::kKey];
        for (size_t i = 0; i < bootloader.count; i++)
            std::copy_n(bootloader.keys[i].data(), link::update_bytes::kKey,
                        ids + i * link::update_bytes::kKey);
        writer.add_bytes(link::update_key::kBootloaderKeys,
                         ConstByteSpan(ids, bootloader.count * link::update_bytes::kKey));
    }
    return writer.finish();
}

}
