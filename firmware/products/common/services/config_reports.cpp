#include <algorithm>
#include <cstring>

#include "core/comms/identity_frames.h"
#include "core/comms/update_frames.h"
#include "core/dfu/image.h"
#include "core/util/cbor.h"
#include "core/util/span.h"
#include "ports/link.h"
#include "products/common/services/config_service.h"
#include "protocols/adsb/registration.h"
#include "protocols/adsb/version.h"
#include "protocols/adsl/version.h"
#include "protocols/alptas/version.h"

namespace skyblip::common {

namespace {
constexpr int kFlashFrameBytes = 64;
static_assert(link::identity_bytes::kDeviceId == identity::kDeviceIdBytes,
              "the identity frame carries the whole DEVICEID");

struct StackVersion {
    comms::RadioProtocol protocol;
    uint32_t key;
    const char* version;
};

constexpr StackVersion kStackVersions[] = {
    {comms::RadioProtocol::Adsb, link::protocols_key::kAdsbVersion, adsb::kVersion},
    {comms::RadioProtocol::Adsl, link::protocols_key::kAdslVersion, adsl::kVersion},
    {comms::RadioProtocol::Alptas, link::protocols_key::kAlptasVersion, alptas::kVersion},
};
}

int ConfigService::format_status(uint8_t* out, int capacity, std::optional<uint32_t> revision) {
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, link::Command::Status);
    writer.add_code(link::status_key::kFlight, flight_state_);
    writer.add_boolean(link::status_key::kUpload, upload_allowed());
    const power::BatteryState& battery = diagnostics_.battery;
    if (battery.valid) writer.add_unsigned(link::status_key::kBatteryPercent, battery.percent);
    writer.add_boolean(link::status_key::kCharging, battery.charging);
    writer.add_code(link::status_key::kPowerLevel, diagnostics_.power_level);
    writer.add_boolean(link::status_key::kWentDarkFlat, went_dark_flat_);
    if (bravo_ != comms::BravoState::Unpaired) writer.add_code(link::status_key::kBravo, bravo_);
    const comms::OwnTransponderHeard heard =
        own_transponder_.value_or(comms::OwnTransponderHeard{});
    char registration[comms::kPeerCallsignBytes]{};
    adsb::registration(registration, sizeof(registration), heard.callsign, heard.address);
    if (own_transponder_) writer.add_unsigned(link::status_key::kOwnTransponder, heard.address);
    if (registration[0] != 0)
        writer.add_text(link::status_key::kOwnTransponderCallsign, registration);
    if (heard.aircraft_category != 0)
        writer.add_unsigned(link::status_key::kOwnTransponderCategory, heard.aircraft_category);
    if (no_tx_ != timing::NoTx::None) writer.add_code(link::status_key::kNoTx, no_tx_);
    if (own_flarm_) writer.add_unsigned(link::status_key::kOwnFlarm, *own_flarm_);
    if (battery.charged) writer.add_boolean(link::status_key::kCharged, true);
    if (screen_test_ != comms::ScreenTestStep::None)
        writer.add_code(link::status_key::kScreenTest, screen_test_);
    if (revision) writer.add_unsigned(link::status_key::kAircraftRevision, *revision);
    if (screen_test_ != comms::ScreenTestStep::None)
        writer.add_boolean(link::status_key::kScreenReference, true);
    if (screen_test_ != comms::ScreenTestStep::None)
        writer.add_unsigned(link::status_key::kScreenDrives,
                            static_cast<uint32_t>(comms::kScreenTestDrives));
    return writer.finish();
}

void ConfigService::send_status() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes = format_status(frame, static_cast<int>(sizeof(frame)));
    if (bytes == 0) {
        diagnostics_.link_drops++;
        status_push_due_ = false;
        return;
    }
    (void)reply(frame, bytes);
}

void ConfigService::send_station_status() {
    const int limit = std::min(comms::kSmallestSupportedPayloadBytes,
                               channel_.payload_bytes_to(channel_.claim().holder()));
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes = hooks_->format_station_status(frame, limit);
    if (bytes <= 0) {
        refuse_too_wide();
        return;
    }
    const Status sent = reply(frame, bytes);
    if (is_ok(sent) || sent == Status::WouldBlock) hooks_->on_station_status_sent();
}

void ConfigService::send_defaults() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int limit = policy_.refuse_wide_config
                          ? std::min(comms::kSmallestSupportedPayloadBytes,
                                     channel_.payload_bytes_to(channel_.claim().holder()))
                          : comms::kSmallestSupportedPayloadBytes;
    cbor::Writer writer(frame, limit);
    writer.add_code(link::kCommandKey, link::Command::Defaults);
    store_.write_default_fields(writer);
    const int bytes = writer.finish();
    if (policy_.refuse_wide_config && bytes <= 0) {
        refuse_too_wide();
        return;
    }
    (void)reply(frame, bytes);
}

void ConfigService::push_status() {
    if (channel_.replying()) {
        status_push_due_ = true;
        return;
    }
    const std::optional<uint32_t> revision = store_.aircraft_revision();
    const bool revised = aircraft_changed();
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes =
        format_status(frame, static_cast<int>(sizeof(frame)), revised ? revision : std::nullopt);
    if (bytes == 0) {
        diagnostics_.link_drops++;
        status_push_due_ = false;
        if (revised) told_revision_ = revision;
        return;
    }
    status_push_due_ = channel_.broadcast(frame, bytes) == Status::WouldBlock;
    if (revised && !status_push_due_) told_revision_ = revision;
}

void ConfigService::send_timing() {
    if (timing_statistics_ == nullptr) {
        acknowledge(false, link::Reason::NoStatistics);
        return;
    }
    channel_.start_timing(*timing_statistics_);
}

void ConfigService::send_flash() {
    if (durable_writes_ == nullptr) {
        acknowledge(false, link::Reason::NoStatistics);
        return;
    }
    reply_cbor<kFlashFrameBytes>(link::Command::Flash, [this](cbor::Writer& writer) {
        writer.add_boolean(link::flash_key::kWritable, settings_writable());
        writer.add_unsigned(link::flash_key::kRequests, durable_writes_->requests());
        writer.add_unsigned(link::flash_key::kWrites, durable_writes_->writes());
        writer.add_unsigned(link::flash_key::kForced, durable_writes_->forced());
        writer.add_unsigned(link::flash_key::kWorstWaitMs, durable_writes_->worst_wait_ms());
        writer.add_boolean(link::flash_key::kPending, durable_writes_->pending());
        writer.add_unsigned(link::flash_key::kBudgetMs, timing::DurableWriteWindow::kWorstWriteMs);
        writer.add_unsigned(link::flash_key::kBoundMs, timing::DurableWriteWindow::kDeferCeilingMs);
    });
}

void ConfigService::send_radio() {
    channel_.start_diagnostics(diagnostics_, link::Command::Radio,
                               comms::DiagnosticsReport::Group::Radio);
}

void ConfigService::send_update() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    (void)reply(frame, format_update(frame, static_cast<int>(sizeof(frame))));
}

void ConfigService::send_install_report() {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const dfu::Landing* landing = landing_ ? &*landing_ : nullptr;
    (void)reply(frame, comms::encode_install_report(install_report_, landing, frame,
                                                    static_cast<int>(sizeof(frame))));
}

void ConfigService::send_protocols() {
    reply_cbor<comms::kSmallestSupportedPayloadBytes>(
        link::Command::Protocols, [this](cbor::Writer& writer) {
            for (const StackVersion& stack : kStackVersions)
                if (carries(stack.protocol)) writer.add_text(stack.key, stack.version);
        });
}

void ConfigService::send_identity(const events::Peer& peer) {
    comms::FirmwareIdentity firmware{};
    if (!comms::read_firmware_identity(dfu_, product_, variant_, firmware)) {
        channel_.acknowledge_to(peer, false, link::Reason::NoVersion);
        return;
    }
    comms::IdentityFrame fields{};
    comms::make_identity_frame(identity_->unit(), firmware, serves_usb_link_, fields,
                               capabilities_);
    constexpr int kIdentityBufferBytes = comms::IdentityLink::kIdentityFrameBytes + 6;
    const int limit = std::min(kIdentityBufferBytes, channel_.payload_bytes_to(peer.session_id));
    uint8_t frame[kIdentityBufferBytes];
    const int bytes = comms::encode_identity(fields, frame, limit);
    if (bytes <= 0 || channel_.deliver(peer, frame, bytes) == Status::OutOfRange)
        channel_.acknowledge_to(peer, false, link::Reason::SmallMtu);
}

bool ConfigService::carries(comms::RadioProtocol protocol) const {
    return std::any_of(radio_protocols_.begin(), radio_protocols_.end(),
                       [protocol](comms::RadioProtocol carried) { return carried == protocol; });
}

void ConfigService::push_update(const events::Peer& peer) {
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    (void)channel_.deliver(peer, frame, format_update(frame, static_cast<int>(sizeof(frame))));
}

int ConfigService::format_update(uint8_t* out, int capacity) {
    comms::UpdateFrame fields{};
    fields.image_state = image_state_;
    fields.record = &update_record_;
    fields.settings_fallback = settings_fallback_;
    fields.swap_powered = swap_powered();
    fields.hub_image = hub_image_;
    fields.dfu = dfu_;
    fields.panel_id = panel_id_;
    return comms::encode_update(fields, out, capacity);
}

void ConfigService::send_diagnostics() {
    if (diagnostics_.refreshes == 0) {
        acknowledge(false, link::Reason::NoStatistics);
        return;
    }
    channel_.start_diagnostics(diagnostics_, link::Command::Diagnostics);
}

}
