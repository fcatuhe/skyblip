#include "products/skypost/services/link.h"

#include <algorithm>
#include <cstring>

#include "core/dfu/update.h"
#include "core/flight/state.h"
#include "core/identity/activation.h"
#include "core/power/battery.h"
#include "core/util/cbor.h"

namespace skyblip::skypost {

namespace {

static_assert(sizeof("activate 3F2A skyPost") - 1 <= identity::kBluetoothNameBytes,
              "the unactivated skyPost name fits");

constexpr uint32_t capability_bit(link::Capability capability) {
    return uint32_t{1} << static_cast<uint8_t>(capability);
}

constexpr uint32_t kStationCapabilities = capability_bit(link::Capability::StationStatus) |
                                          capability_bit(link::Capability::Browsers) |
                                          capability_bit(link::Capability::WifiUpdate);

constexpr uint64_t kStationSetKeys = (uint64_t{1} << link::kCommandKey) | link::kSkypostConfigKeys;

constexpr bool matches(ports::WifiJoinError port, link::WifiJoinError wire) {
    return static_cast<uint8_t>(port) == static_cast<uint8_t>(wire);
}
static_assert(matches(ports::WifiJoinError::None, link::WifiJoinError::None) &&
                  matches(ports::WifiJoinError::Failed, link::WifiJoinError::Failed) &&
                  matches(ports::WifiJoinError::WrongPassword,
                          link::WifiJoinError::WrongPassword) &&
                  matches(ports::WifiJoinError::TimedOut, link::WifiJoinError::TimedOut) &&
                  matches(ports::WifiJoinError::NotFound, link::WifiJoinError::NotFound) &&
                  matches(ports::WifiJoinError::NoAddress, link::WifiJoinError::NoAddress),
              "ports::WifiJoinError codes match link::WifiJoinError");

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
        writer.add_code(key::kWifiJoinError, snapshot.feed.wifi.join_error);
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

common::ConfigPolicy LinkService::station_policy() {
    common::ConfigPolicy policy{};
    policy.set_keys = kStationSetKeys;
    policy.config_frame_bytes = kConfigFrameBytes;
    policy.serve_diagnostics = false;
    policy.serve_recovery = false;
    policy.serve_power_off = false;
    policy.serve_gnss_cold_start = false;
    policy.serve_firmware_channel = false;
    policy.serve_station_status = true;
    policy.push_airborne_status = false;
    policy.enforce_rx_mtu = true;
    policy.refuse_wide_config = true;
    policy.validate_cbor = true;
    policy.downgrade_follows_release = true;
    policy.immediate_unlock = true;
    policy.cancel_closes_upload_window = true;
    return policy;
}

LinkService::LinkService(ports::Link& link, ports::Dfu& dfu, ports::KeyValueStore& key_value,
                         ports::Identity& identity, ports::Random& random,
                         identity::Variant variant, const PowerService& power,
                         UpdateService& update, Settings& settings, const StationSnapshot& snapshot,
                         StationControl& control)
    : link_(link),
      dfu_(dfu),
      key_value_(key_value),
      variant_(variant),
      power_(power),
      update_(update),
      snapshot_(snapshot),
      control_(control),
      unit_(identity, random),
      identity_(unit_),
      store_(settings, unit_, key_value, control),
      config_(link, store_, &dfu) {
    config_.set_policy(station_policy());
    config_.set_hooks(this);
    config_.set_identity(&identity_);
    config_.set_product(dfu::Product::Skypost);
    config_.set_variant(variant_);
    config_.set_capabilities(kStationCapabilities);
    config_.serve_usb_link();
    config_.set_flight_state(flight::FlightState::Ground);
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

void LinkService::load_boot() {
    unit_.load();
    identity_.close();
    store_.load();
}

void LinkService::begin(uint32_t now_ms) {
    now_ms_ = now_ms;
    load_browsers();
    adopt_install_trust();
    if (update_.state().confirmed && power_.may_write_settings()) store_.retire_legacy();
    sync_state();
    config_.reset_session();
    config_.tick(now_ms);
    publish_upload_verdict();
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
                                   unit_.activation(), "skyPost");
    advertised_ = link_.advertise_as(name) == Status::Ok;
}

void LinkService::sync_state() {
    const PowerState& power = power_.state();
    power::BatteryState battery{};
    battery.valid = power.percent_valid;
    battery.percent = power.percent;
    battery.charging = power.charging;
    config_.set_battery_state(battery, power.level);
    config_.set_went_dark_flat(power.battery_flat);
    config_.set_power_gates(power_.may_write_settings(), power_.may_update());
    config_.set_image_state(update_.image_state(),
                            update_.update_record().value_or(dfu::UpdateRecord{}));
    config_.set_install_report(update_.install_report() ? &*update_.install_report() : nullptr);
    config_.set_settings_fallback(store_.fallback());
}

void LinkService::publish_upload_verdict() {
    dfu_.publish_approved_version(config_.approved_version());
    dfu_.publish_upload_allowed(config_.upload_allowed());
}

void LinkService::resume_replies(uint32_t now_ms) {
    now_ms_ = now_ms;
    config_.release_departed_holder();
    config_.resume_replies(now_ms);
    publish_upload_verdict();
}

void LinkService::tick(uint32_t now_ms) {
    now_ms_ = now_ms;
    advertise(now_ms);
    sync_state();
    config_.tick(now_ms);
    (void)config_.take_confirmed();
    publish_upload_verdict();
    if (update_.state().confirmed && power_.may_write_settings()) store_.retire_legacy();
    drain_browsers();
    drain_install_trust();
}

void LinkService::notify_status(uint32_t now_ms) {
    now_ms_ = now_ms;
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
    if (!status_push_due_ || config_.busy_for_push()) return;
    const int limit = std::min(comms::kSmallestSupportedPayloadBytes, config_.payload_bytes());
    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes = skypost::format_station_status(snapshot_, frame, limit);
    if (bytes <= 0) {
        last_status_ = current;
        status_push_due_ = false;
        return;
    }
    status_push_due_ = config_.broadcast_frame(frame, bytes) == Status::WouldBlock;
    if (!status_push_due_) last_status_ = current;
}

void LinkService::on_link_up(const events::LinkUp& event) {
    sync_state();
    config_.on_link_up(event);
}

void LinkService::on_link_down(const events::LinkDown& event) {
    config_.on_link_down(event);
    publish_upload_verdict();
}

void LinkService::on_rx(const events::RxFrame& frame, uint32_t now_ms) {
    now_ms_ = now_ms;
    sync_state();
    config_.on_rx(frame);
    publish_upload_verdict();
    drain_browsers();
}

void LinkService::confirm() {
    sync_state();
    config_.confirm();
    publish_upload_verdict();
    drain_browsers();
}

void LinkService::cancel() {
    sync_state();
    config_.cancel();
    publish_upload_verdict();
}

PromptKind LinkService::prompt() const {
    switch (config_.pending()) {
        case common::Pending::Set: return PromptKind::Settings;
        case common::Pending::Register: return PromptKind::Register;
        case common::Pending::Dfu: return PromptKind::Update;
        default: return PromptKind::None;
    }
}

const char* LinkService::prompt_detail() const {
    switch (config_.pending()) {
        case common::Pending::Set: return config_.prompt_detail();
        case common::Pending::Register: return "skyblip.eu";
        case common::Pending::Dfu:
            (void)dfu::format_version(config_.requested_version(), dfu_detail_,
                                      sizeof(dfu_detail_));
            return dfu_detail_;
        default: return "";
    }
}

int LinkService::format_station_status(uint8_t* out, int capacity) {
    return skypost::format_station_status(snapshot_, out, capacity);
}

void LinkService::on_station_status_sent() {
    last_status_ = status_key_of(snapshot_);
    status_push_due_ = false;
}

bool LinkService::reserve_staging() { return update_.reserve_staging(); }

void LinkService::release_staging() { update_.release_staging(); }

bool LinkService::install_staged(const ports::ImageVersion& version) {
    store_.keep_for_revert();
    return update_.install_staged(version);
}

void LinkService::on_unlocked() {
    control_.on_activated();
    refresh_advertising(now_ms_);
}

void LinkService::load_browsers() {
    if (!key_value_.ready()) return;
    uint8_t blob[comms::TrustedBrowsers::kBlobBytes];
    size_t blob_bytes = 0;
    if (!is_ok(key_value_.read(kBrowsersKey, blob, sizeof(blob), blob_bytes))) return;
    (void)config_.trusted_browsers().adopt(blob, blob_bytes);
}

void LinkService::adopt_install_trust() {
    if (!key_value_.ready() || !install_trust_.adopt(dfu_, config_.trusted_browsers())) return;
    config_.note_browsers_changed();
}

void LinkService::drain_browsers() {
    if (!config_.browsers_dirty() || !power_.may_write_settings() || !key_value_.ready()) return;
    uint8_t blob[comms::TrustedBrowsers::kBlobBytes];
    const size_t blob_bytes = config_.trusted_browsers().to_blob(blob, sizeof(blob));
    if (!is_ok(key_value_.write(kBrowsersKey, blob, blob_bytes))) return;
    config_.clear_browsers_dirty();
    install_trust_.landed();
}

void LinkService::drain_install_trust() {
    if (!install_trust_.erase_due() || !power_.may_write_settings()) return;
    (void)install_trust_.erase(dfu_);
}

}
