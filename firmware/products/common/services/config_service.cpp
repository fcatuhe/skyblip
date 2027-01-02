#include "products/common/services/config_service.h"

#include <algorithm>
#include <cstring>

#include "core/events/link.h"
#include "core/util/cbor.h"
#include "core/util/span.h"

namespace skyblip::common {

namespace {
link::Reason settings_refusal(Status status) {
    switch (status) {
        case Status::OutOfRange: return link::Reason::OutOfRange;
        case Status::Conflict: return link::Reason::NotOwnTransponder;
        case Status::Mismatch: return link::Reason::NotOwnFlarm;
        case Status::Unsupported: return link::Reason::SetOnGo;
        case Status::Stale: return link::Reason::AircraftChanged;
        case Status::Full: return link::Reason::AircraftFull;
        case Status::Duplicate: return link::Reason::AircraftTaken;
        case Status::Down: return link::Reason::Flash;
        default: return link::Reason::Invalid;
    }
}

bool stages_prompt(link::Command command) {
    switch (command) {
        case link::Command::Set:
        case link::Command::Dfu:
        case link::Command::Recovery:
        case link::Command::PowerOff:
        case link::Command::GnssColdStart:
        case link::Command::Register:
        case link::Command::Capture:
        case link::Command::Pair: return true;
        default: return false;
    }
}
}

void ConfigService::reset_session() {
    install_committed_ = false;
    forget_holder();
    close_upload_window();
    landing_.reset();
}

void ConfigService::refuse_or_owe(link::Reason reason) {
    if (channel_.replying())
        refusal_owed_ = reason;
    else
        refuse(reason);
}

bool ConfigService::reserve_staging() {
    if (staging_reserved_) return true;
    if (hooks_ != nullptr && !hooks_->reserve_staging()) return false;
    staging_reserved_ = true;
    return true;
}

void ConfigService::release_staging() {
    if (!staging_reserved_) return;
    staging_reserved_ = false;
    if (hooks_ != nullptr) hooks_->release_staging();
}

void ConfigService::close_upload_window() {
    upload_window_open_ = false;
    install_held_ = false;
    release_staging();
}

void ConfigService::tick(uint32_t now_ms) {
    channel_.tick(now_ms);
    if (policy_.push_airborne_status && (status_push_due_ || aircraft_changed()) && link_up())
        push_status();
    note_upload_finished();
    if (upload_window_open_ && !install_held_ &&
        now_ms - upload_window_opened_ms_ >= kUploadWindowMs) {
        upload_window_open_ = false;
        if (pending_ != Pending::Dfu) release_staging();
        refusal_owed_ = link::Reason::WindowClosed;
    }
    if (identity_ != nullptr) identity_->tick(now_ms);
    if (pending_ != Pending::None && now_ms - pending_since_ms_ >= kPromptCeilingMs) {
        if (pending_ == Pending::Dfu && !upload_window_open_) release_staging();
        pending_ = Pending::None;
        pending_set_bytes_ = 0;
        refuse_or_owe(link::Reason::Expired);
    }
    flush_pairing_acks();
    if (refusal_owed_ && !channel_.replying()) {
        const link::Reason reason = *refusal_owed_;
        refusal_owed_.reset();
        refuse(reason);
    }
    if (install_held_ && !in_flight() && pending_ == Pending::None && !channel_.replying())
        install_received_image();
}

void ConfigService::set_flight_state(flight::FlightState state) {
    const bool changed = state != flight_state_;
    flight_state_ = state;
    if (pending_ != Pending::None && !prompt_allowed()) {
        if (pending_ == Pending::Dfu && !upload_window_open_) release_staging();
        pending_ = Pending::None;
        pending_set_bytes_ = 0;
        refuse_or_owe(link::Reason::InFlight);
    }
    if (policy_.push_airborne_status && changed && link_up()) push_status();
}

void ConfigService::on_link_up(const events::LinkUp& event) {
    if (image_state_ != dfu::ImageState::Confirmed ||
        settings_fallback_ != settings::Fallback::None)
        push_update(events::Peer{event.session_id, event.connection});
}

void ConfigService::on_link_down(const events::LinkDown& event) {
    diagnostics_.link_drop_reason = event.reason;
    const events::Peer peer{event.session_id, event.connection};
    forget_peer(peer);
    if (channel_.disconnect(peer)) forget_holder();
}

void ConfigService::release_departed_holder() {
    const events::Peer holder = channel_.claim().peer();
    if (!channel_.release_departed_holder()) return;
    forget_peer(holder);
    forget_holder();
}

void ConfigService::forget_peer(const events::Peer& peer) {
    if (identity_ != nullptr) identity_->forget(peer);
    browsers_.forget(peer);
    if (pairing_peer_ == peer) pairing_peer_.reset();
    drop_pairing_acks_for(peer);
}

void ConfigService::forget_holder() {
    refused_on_device_ = false;
    pending_ = Pending::None;
    pending_set_bytes_ = 0;
    refusal_owed_.reset();
    note_upload_finished();
    if (!install_held_ && !install_committed_) close_upload_window();
}

void ConfigService::note_upload_finished() {
    install_held_ = upload_window_open_ && dfu_ != nullptr && dfu_->upload_finished();
}

namespace {
uint8_t battery_step(uint8_t percent) {
    return static_cast<uint8_t>(percent / kBatteryPushStepPercent);
}
}

void ConfigService::set_battery_state(const power::BatteryState& battery, power::PowerLevel level) {
    const bool charging_changed = battery.charging != diagnostics_.battery.charging ||
                                  battery.charged != diagnostics_.battery.charged;
    const bool level_changed = level != diagnostics_.power_level;
    const bool step_changed =
        battery_step(battery.percent) != battery_step(diagnostics_.battery.percent);

    diagnostics_.battery = battery;
    diagnostics_.power_level = level;

    if (policy_.push_airborne_status && link_up() &&
        (charging_changed || level_changed || step_changed))
        push_status();
}

void ConfigService::set_bravo_state(comms::BravoState state) {
    const bool changed = state != bravo_;
    bravo_ = state;
    if (policy_.push_airborne_status && changed && link_up()) push_status();
}

void ConfigService::set_no_tx(timing::NoTx reason) {
    const bool changed = reason != no_tx_;
    no_tx_ = reason;
    if (policy_.push_airborne_status && changed && link_up()) push_status();
}

void ConfigService::set_own_transponder(const std::optional<comms::OwnTransponderHeard>& heard) {
    const bool changed = heard != own_transponder_;
    own_transponder_ = heard;
    if (policy_.push_airborne_status && changed && link_up()) push_status();
}

void ConfigService::set_screen_test(comms::ScreenTestStep step) {
    const bool changed = step != screen_test_;
    screen_test_ = step;
    if (policy_.push_airborne_status && changed && link_up()) push_status();
}

void ConfigService::set_own_flarm(std::optional<uint32_t> flarm_id) {
    const bool changed = flarm_id != own_flarm_;
    own_flarm_ = flarm_id;
    if (policy_.push_airborne_status && changed && link_up()) push_status();
}

void ConfigService::stage(Pending pending, link::Reason reason) {
    pending_ = pending;
    pending_since_ms_ = channel_.now_ms();
    prompt_enrolls_ =
        !channel_.is_wired(channel_.claim().peer()) && browsers_.enrolls(channel_.claim().peer());
    prompts_staged_++;
    prompt_detail_[0] = 0;
    channel_.acknowledge_pending(reason);
}

void ConfigService::request_firmware(const cbor::Reader& frame) {
    char text[dfu::kVersionTextBytes];
    ports::ImageVersion version;
    if (frame.read_text(link::dfu_key::kVersion, text, sizeof(text)) != Status::Ok ||
        !dfu::parse_version(text, version)) {
        acknowledge(false, link::Reason::NoVersion);
        return;
    }
    note_upload_finished();
    if (install_held_ || install_committed_ || !reserve_staging()) {
        acknowledge(false, link::Reason::Busy);
        return;
    }
    ports::ImageVersion running;
    const bool downgrade =
        dfu_ != nullptr &&
        (policy_.downgrade_follows_release ? !dfu_->release_build() : dfu_->downgrade_allowed());
    if (dfu_ != nullptr && dfu_->running_version(running) &&
        dfu::version_refusal(running, version, downgrade) != nullptr) {
        if (!upload_window_open_) release_staging();
        acknowledge(false, link::Reason::Older);
        return;
    }
    if (!swap_powered()) {
        if (!upload_window_open_) release_staging();
        acknowledge(false, link::Reason::LowPower);
        return;
    }
    requested_version_ = version;
    if (trusted_browser() || wired_ground()) {
        open_upload_window();
        acknowledge(true, link::Reason::Dfu);
        return;
    }
    if (policy_.cancel_closes_upload_window) upload_window_open_ = false;
    stage(Pending::Dfu, link::Reason::ConfirmDfu);
    (void)format_dfu_detail(prompt_detail_, sizeof(prompt_detail_), version);
}

void ConfigService::install_received_image() {
    upload_window_open_ = false;
    install_held_ = false;
    ports::ImageVersion staged;
    bool keep_staging = false;
    if (!dfu_->staged_version(staged)) {
        refuse_landing(link::Reason::NothingStaged);
    } else if (staged != approved_version_) {
        refuse_landing(link::Reason::NotApproved);
    } else if (!dfu::staged_trusted(*dfu_)) {
        refuse_landing(link::Reason::WrongKey);
    } else if (!swap_powered()) {
        if (channel_.live(upload_peer_))
            channel_.acknowledge_to(upload_peer_, false, link::Reason::LowPower);
    } else if (hooks_ != nullptr && !hooks_->install_staged(staged)) {
        if (channel_.live(upload_peer_))
            channel_.acknowledge_to(upload_peer_, false, link::Reason::Flash);
    } else {
        keep_staging = true;
        install_committed_ = true;
        confirmed_ = Action::Install;
        if (channel_.live(upload_peer_))
            channel_.acknowledge_to(upload_peer_, true, link::Reason::Install);
    }
    if (!keep_staging) release_staging();
}

void ConfigService::refuse_landing(link::Reason reason) {
    landing_ = dfu::landing_of(*dfu_);
    if (channel_.live(upload_peer_)) channel_.acknowledge_to(upload_peer_, false, reason);
}

void ConfigService::on_rx(const events::RxFrame& frame) {
    if (frame.endpoint != events::Endpoint::Config) return;
    const events::Peer peer = events::peer_of(frame);
    const cbor::Reader reader(ConstByteSpan(frame.data.data(), frame.bytes));
    if (policy_.validate_cbor && !reader.valid()) {
        if (channel_.admit(peer)) acknowledge(false, link::Reason::Invalid);
        return;
    }
    const Result<uint32_t> code = reader.read_unsigned(link::kCommandKey);
    if (code.ok() && code.value() == static_cast<uint32_t>(link::Command::Identity)) {
        if (!answers(link::Command::Identity)) {
            channel_.acknowledge_to(peer, false, link::Reason::UnknownCommand);
            return;
        }
        if (!reader.keys_within(link::host_keys(link::Command::Identity))) {
            channel_.acknowledge_to(peer, false, link::Reason::Invalid);
            return;
        }
        send_identity(peer);
        return;
    }
    if (!channel_.admit(peer)) return;
    if (!code.ok()) {
        acknowledge(false, link::Reason::NoCommand);
        return;
    }
    const link::Command command = code.value() <= UINT8_MAX
                                      ? static_cast<link::Command>(code.value())
                                      : link::Command::Acknowledgement;
    if (!answers(command)) {
        acknowledge(false, link::Reason::UnknownCommand);
        return;
    }
    const uint64_t allowed_keys =
        command == link::Command::Set ? policy_.set_keys : link::host_keys(command);
    if (!reader.keys_within(allowed_keys)) {
        acknowledge(false, link::Reason::Invalid);
        return;
    }
    if (stages_prompt(command) && prompt_refused()) return;
    switch (command) {
        case link::Command::Get: send_config(); return;
        case link::Command::Defaults: send_defaults(); return;
        case link::Command::Status: send_status(); return;
        case link::Command::StationStatus: send_station_status(); return;
        case link::Command::Timing: send_timing(); return;
        case link::Command::Flash: send_flash(); return;
        case link::Command::Radio: send_radio(); return;
        case link::Command::Update: send_update(); return;
        case link::Command::Diagnostics: send_diagnostics(); return;
        case link::Command::Set: stage_settings(frame); return;
        case link::Command::Dfu:
        case link::Command::Recovery:
        case link::Command::PowerOff:
        case link::Command::GnssColdStart: answer_prompt_request(command, reader); return;
        case link::Command::Challenge: challenge(); return;
        case link::Command::Register: register_unit(reader); return;
        case link::Command::Unlock: unlock(reader); return;
        case link::Command::Attest: attest(reader); return;
        case link::Command::Capture: request_capture(reader); return;
        case link::Command::Pair: request_pairing(reader); return;
        case link::Command::BrowserChallenge: browser_challenge(); return;
        case link::Command::TrustBrowser: trust_browser(reader); return;
        case link::Command::Browsers: send_browser(reader); return;
        case link::Command::ForgetBrowser: forget_browser(reader); return;
        case link::Command::InstallReport: send_install_report(); return;
        case link::Command::Protocols: send_protocols(); return;
        case link::Command::AircraftList: send_aircraft(reader); return;
        default: return;
    }
}

bool ConfigService::answers(link::Command command) const {
    switch (command) {
        case link::Command::Get:
        case link::Command::Defaults:
        case link::Command::Status:
        case link::Command::Update:
        case link::Command::InstallReport:
        case link::Command::Set:
        case link::Command::Dfu: return true;
        case link::Command::Timing:
        case link::Command::Flash:
        case link::Command::Radio:
        case link::Command::Diagnostics: return policy_.serve_diagnostics;
        case link::Command::Recovery: return policy_.serve_recovery;
        case link::Command::PowerOff: return policy_.serve_power_off;
        case link::Command::GnssColdStart: return policy_.serve_gnss_cold_start;
        case link::Command::StationStatus: return policy_.serve_station_status && hooks_ != nullptr;
        case link::Command::Challenge:
        case link::Command::Register:
        case link::Command::Unlock:
        case link::Command::Attest:
        case link::Command::Identity:
        case link::Command::BrowserChallenge:
        case link::Command::TrustBrowser:
        case link::Command::Browsers:
        case link::Command::ForgetBrowser: return identity_ != nullptr;
        case link::Command::Capture: return serves_captures_;
        case link::Command::Protocols: return !radio_protocols_.empty();
        case link::Command::Pair: return pairing_side_ != PairingSide::None;
        case link::Command::AircraftList: return store_.keeps_aircraft();
        case link::Command::Acknowledgement:
        case link::Command::Config:
        case link::Command::Registration:
        case link::Command::Attestation:
        case link::Command::List:
        case link::Command::Read:
        case link::Command::Erase:
        case link::Command::Log:
        case link::Command::Session:
        case link::Command::Chunk:
        case link::Command::Ownship:
        case link::Command::Observation:
        case link::Command::Health:
        case link::Command::PeerClaim:
        case link::Command::Browser:
        case link::Command::Aircraft: return false;
    }
    return false;
}

void ConfigService::send_config() {
    uint8_t frame[kWidestConfigFrameBytes];
    const int capacity = policy_.refuse_wide_config
                             ? std::min(policy_.config_frame_bytes,
                                        channel_.payload_bytes_to(channel_.claim().holder()))
                             : policy_.config_frame_bytes;
    cbor::Writer writer(frame, std::min(capacity, kWidestConfigFrameBytes));
    writer.add_code(link::kCommandKey, link::Command::Config);
    store_.write_fields(writer, paired_tag_);
    if (policy_.serve_firmware_channel) write_channel(writer);
    store_.write_later_fields(writer);
    const int bytes = writer.finish();
    if (policy_.refuse_wide_config && bytes <= 0) {
        refuse_too_wide();
        return;
    }
    told_revision_ = store_.aircraft_revision();
    (void)reply(frame, bytes);
}

void ConfigService::send_aircraft(const cbor::Reader& frame) {
    const Result<uint32_t> index = frame.read_unsigned(link::aircraft_list_key::kIndex);
    if (!index.ok()) {
        refuse(link::Reason::Invalid);
        return;
    }
    reply_cbor<comms::kSmallestSupportedPayloadBytes>(
        link::Command::Aircraft, [this, index](cbor::Writer& writer) {
            store_.write_aircraft_fields(writer, index.value());
        });
}

void ConfigService::stage_settings(const events::RxFrame& frame) {
    const int peer_mtu = channel_.payload_bytes_to(channel_.claim().holder());
    if (policy_.enforce_rx_mtu && frame.bytes > peer_mtu) {
        refuse_too_wide();
        return;
    }
    if (in_flight() && !trusted_browser()) {
        acknowledge(false, link::Reason::InFlight);
        return;
    }
    if (!settings_writable()) {
        acknowledge(false, link::Reason::LowPower);
        return;
    }
    const cbor::Reader reader(ConstByteSpan(frame.data.data(), frame.bytes));
    if (policy_.serve_firmware_channel && !reader.keys_within(~kChannelKeys)) {
        choose_channel(reader);
        return;
    }
    char detail[sizeof(prompt_detail_)]{};
    const Status described =
        store_.describe_changes(reader, detail, static_cast<int>(sizeof(detail)));
    if (described != Status::Ok) {
        acknowledge(false, settings_refusal(described));
        return;
    }
    if (!store_.config_fits(reader, peer_mtu)) {
        refuse_too_wide();
        return;
    }
    if (trusted_browser()) {
        apply_settings(reader);
        return;
    }
    if (wired_ground()) {
        apply_settings(reader, false);
        return;
    }
    if (!store_.asks_pilot(reader)) {
        apply_settings(reader, false);
        return;
    }
    pending_set_bytes_ = frame.bytes;
    std::memcpy(pending_set_frame_, frame.data.data(), frame.bytes);
    stage(Pending::Set, link::Reason::Confirm);
    std::memcpy(prompt_detail_, detail, sizeof(detail));
}

void ConfigService::apply_settings(const cbor::Reader& frame, bool remember) {
    const Status applied = store_.apply(frame);
    if (applied != Status::Ok) {
        acknowledge(false, settings_refusal(applied));
        return;
    }
    if (remember) remember_browser();
    settings_dirty_ = true;
    acknowledge(true);
}

void ConfigService::open_upload_window() {
    approved_version_ = requested_version_;
    upload_peer_ = channel_.claim().peer();
    upload_window_open_ = true;
    install_held_ = false;
    upload_window_opened_ms_ = channel_.now_ms();
    landing_.reset();
    if (dfu_) dfu_->forget_upload();
}

}
