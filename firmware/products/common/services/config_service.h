#ifndef SKYBLIP_PRODUCTS_COMMON_SERVICES_CONFIG_SERVICE_H
#define SKYBLIP_PRODUCTS_COMMON_SERVICES_CONFIG_SERVICE_H

#include <array>
#include <optional>
#include <span>

#include "core/comms/browser_link.h"
#include "core/comms/config.h"
#include "core/comms/diagnostics.h"
#include "core/comms/identity_link.h"
#include "core/comms/link_claim.h"
#include "core/comms/link_registry.h"
#include "core/comms/peer.h"
#include "core/comms/radio_protocols.h"
#include "core/comms/screen_test.h"
#include "core/dfu/channel.h"
#include "core/dfu/install_report.h"
#include "core/dfu/update.h"
#include "core/events/link.h"
#include "core/flight/state.h"
#include "core/identity/variant.h"
#include "core/power/battery.h"
#include "core/power/cutoff.h"
#include "core/power/reset_reason.h"
#include "core/settings/blob.h"
#include "core/timing/durable_write.h"
#include "core/timing/slot_timing_statistics.h"
#include "core/timing/transmit_gate.h"
#include "core/util/cbor.h"
#include "ports/dfu.h"
#include "ports/link.h"
#include "products/common/settings_store.h"

namespace skyblip::common {

enum class Pending : uint8_t {
    None = 0,
    Set = 1,
    Dfu = 2,
    Recovery = 4,
    PowerOff = 5,
    EraseLog = 6,
    GnssColdStart = 7,
    Register = 8,
    Capture = 9,
    Pair = 10
};

enum class Action : uint8_t { PowerOff, Install, Recovery, EraseLog, GnssColdStart, Capture };

struct Confirmed {
    Action action;
    comms::CaptureProfile capture{comms::CaptureProfile::Stop};
    events::Peer peer{0, 0};
};

enum class PairingSide : uint8_t { None, Go, Bravo };

const char* pending_title(Pending pending);
const char* pending_detail(Pending pending);
int format_dfu_detail(char* out, size_t capacity, const ports::ImageVersion& version);
int format_capture_detail(char* out, comms::CaptureProfile profile, uint32_t evicts_flights);
int format_pair_detail(char* out, uint16_t tag);

constexpr uint32_t kPromptCeilingMs = 30u * 1000u;

constexpr uint8_t kBatteryPushStepPercent = 5;

constexpr int kPromptDetailBytes = 128;

constexpr uint64_t kChannelKeys = (uint64_t{1} << link::set_key::kFirmwareChannel) |
                                  (uint64_t{1} << link::set_key::kFirmwareChannelAt);

constexpr int kWidestConfigFrameBytes = 256;

struct ConfigPolicy {
    uint64_t set_keys{link::host_keys(link::Command::Set) & ~link::kSkypostConfigKeys};
    int config_frame_bytes{comms::kSmallestSupportedPayloadBytes};
    bool serve_diagnostics{true};
    bool serve_recovery{true};
    bool serve_power_off{true};
    bool serve_gnss_cold_start{true};
    bool serve_firmware_channel{true};
    bool serve_station_status{false};
    bool push_airborne_status{true};
    bool enforce_rx_mtu{false};
    bool refuse_wide_config{false};
    bool validate_cbor{false};
    bool downgrade_follows_release{false};
    bool immediate_unlock{false};
    bool cancel_closes_upload_window{false};
};

class ConfigHooks {
   public:
    virtual ~ConfigHooks() = default;
    virtual int format_station_status(uint8_t*, int) { return 0; }
    virtual void on_station_status_sent() {}
    virtual bool reserve_staging() { return true; }
    virtual void release_staging() {}
    virtual bool install_staged(const ports::ImageVersion&) { return true; }
    virtual void on_unlocked() {}
};

class ConfigService {
   public:
    ConfigService(ports::Link& link, SettingsStore& store, ports::Dfu* dfu = nullptr,
                  const timing::SlotTimingStatistics* timing_statistics = nullptr)
        : channel_(link, diagnostics_.link_drops),
          store_(store),
          dfu_(dfu),
          timing_statistics_(timing_statistics) {}

    void set_policy(const ConfigPolicy& policy) { policy_ = policy; }
    void set_hooks(ConfigHooks* hooks) { hooks_ = hooks; }
    void set_capabilities(uint32_t capabilities) { capabilities_ = capabilities; }
    void set_power_gates(bool settings_writable, bool swap_powered) {
        settings_writable_override_ = settings_writable;
        swap_powered_override_ = swap_powered;
    }

    void reset_session();

    void set_flight_state(flight::FlightState state);
    flight::FlightState flight_state() const { return flight_state_; }

    void set_durable_writes(const timing::DurableWriteWindow* writes) { durable_writes_ = writes; }

    void set_identity(comms::IdentityLink* identity) { identity_ = identity; }
    bool unlock_due() const { return identity_ != nullptr && identity_->unlock_due(); }
    void settle_unlock();

    comms::TrustedBrowsers& trusted_browsers() { return browsers_.trusted(); }
    bool browsers_dirty() const { return browsers_dirty_; }
    void note_browsers_changed() { browsers_dirty_ = true; }
    void clear_browsers_dirty() { browsers_dirty_ = false; }

    void tick(uint32_t now_ms);

    void resume_replies(uint32_t now_ms) {
        channel_.resume(now_ms);
        flush_pairing_acks();
    }
    bool replying() const { return channel_.replying() || pairing_ack_count_ > 0; }
    bool busy_for_push() const { return replying() || refusal_owed_.has_value() || install_held_; }
    int payload_bytes() const { return channel_.payload_bytes(); }
    Status broadcast_frame(const uint8_t* frame, int bytes) {
        return channel_.broadcast(frame, bytes);
    }

    bool upload_allowed() const { return upload_window_open_ && !install_held_; }
    const ports::ImageVersion& requested_version() const { return requested_version_; }
    const ports::ImageVersion& approved_version() const { return approved_version_; }
    bool receiving_firmware() const { return upload_allowed() && !in_flight(); }
    bool updating() const { return upload_window_open_; }

    void on_link_up(const events::LinkUp& event);
    void on_link_down(const events::LinkDown& event);
    void release_departed_holder();
    void on_rx(const events::RxFrame& frame);
    bool from_live_connection(const events::RxFrame& frame) const {
        return channel_.from_live_connection(frame);
    }

    bool link_up() const { return channel_.link_up(); }
    bool status_push_due() const { return status_push_due_; }
    const comms::LinkClaim& claim() const { return channel_.claim(); }
    bool claim_link(const events::Peer& peer) { return channel_.claim().grant(peer); }
    uint16_t claim_holder() const { return channel_.claim().holder(); }

    void set_battery_state(const power::BatteryState& battery, power::PowerLevel level);

    void set_die_temperature(int16_t die_dc, bool valid) {
        diagnostics_.die_dc = die_dc;
        diagnostics_.die_valid = valid;
    }

    comms::Diagnostics& diagnostics() { return diagnostics_; }
    const comms::Diagnostics& diagnostics() const { return diagnostics_; }

    void set_range_refused(uint32_t count) { diagnostics_.range_refused = count; }

    void set_supply_warned(bool warned) { supply_warned_ = warned; }

    bool settings_writable() const {
        return settings_writable_override_.value_or(power::may_write(
            diagnostics_.power_level, supply_warned_, power::DurableWrite::Settings));
    }

    bool swap_powered() const { return swap_powered_override_.value_or(settings_writable()); }

    void set_image_state(dfu::ImageState state, const dfu::UpdateRecord& record) {
        image_state_ = state;
        update_record_ = record;
    }
    dfu::ImageState image_state() const { return image_state_; }

    void set_install_report(const dfu::InstallReport* report) { install_report_ = report; }

    void set_settings_fallback(settings::Fallback fallback) { settings_fallback_ = fallback; }

    void set_hub_image(const dfu::HubImageReport& report) { hub_image_ = report; }

    void set_product(dfu::Product product) { product_ = product; }

    void set_variant(identity::Variant variant) { variant_ = variant; }

    using PanelId = std::array<uint8_t, link::update_bytes::kPanel>;
    void set_panel_id(const PanelId& id) { panel_id_ = id; }

    void set_radio_protocols(std::span<const comms::RadioProtocol> protocols) {
        radio_protocols_ = protocols;
    }

    bool receives_adsb() const { return carries(comms::RadioProtocol::Adsb); }

    void confirm();
    void cancel();

    Pending pending() const { return pending_; }
    uint32_t prompts_staged() const { return prompts_staged_; }
    bool prompt_allowed_in(flight::FlightState state) const;
    const char* prompt_detail() const;
    cbor::Reader pending_set() const;
    bool prompt_trusts_browser() const {
        return (pending_ == Pending::Set || pending_ == Pending::Dfu ||
                pending_ == Pending::Register || pending_ == Pending::Pair) &&
               prompt_enrolls_ && !channel_.is_wired(channel_.claim().peer()) &&
               browsers_.enrolls(channel_.claim().peer());
    }
    uint32_t prompt_seconds_left(uint32_t now_ms) const;
    bool settings_dirty() const { return settings_dirty_; }
    void clear_dirty() { settings_dirty_ = false; }

    void note_settings_changed() { settings_dirty_ = true; }

    const dfu::ChannelChoice& firmware_channel() const { return firmware_channel_; }
    void set_firmware_channel(const dfu::ChannelChoice& choice) { firmware_channel_ = choice; }

    void set_reset_reason(power::ResetReason reason) { diagnostics_.reset = reason; }
    power::ResetReason reset_reason() const { return diagnostics_.reset; }
    void set_went_dark_flat(bool flat) { went_dark_flat_ = flat; }
    void set_bravo_state(comms::BravoState state) { set_and_push(bravo_, state); }
    void set_own_transponder(const std::optional<comms::OwnTransponderHeard>& heard) {
        set_and_push(own_transponder_, heard);
    }
    void set_own_flarm(std::optional<uint32_t> flarm_id) { set_and_push(own_flarm_, flarm_id); }
    void set_no_tx(timing::NoTx reason) { set_and_push(no_tx_, reason); }

    void serve_captures() { serves_captures_ = true; }
    void serve_screen_test() { serves_screen_test_ = true; }
    void serve_usb_link() { serves_usb_link_ = true; }
    void set_alarm_standing(bool standing) { alarm_standing_ = standing; }
    void set_screen_test(comms::ScreenTestStep step) { set_and_push(screen_test_, step); }
    void set_capture(bool available, bool armed, comms::CaptureProfile profile) {
        capture_available_ = available;
        capture_armed_ = armed;
        diagnostics_.capture_available = available;
        diagnostics_.capture_armed = armed;
        diagnostics_.capture_profile = profile;
    }

    void serve_pairing(PairingSide side) { pairing_side_ = side; }
    void set_paired_tag(std::optional<uint16_t> tag) { paired_tag_ = tag; }
    std::optional<uint16_t> take_pair_request();
    void pairing_ended(link::Reason verdict);

    void request_log_erase();

    std::optional<Confirmed> take_confirmed() {
        if (!confirmed_) return std::nullopt;
        const Confirmed taken{*confirmed_, staged_capture_, log_erase_peer_};
        confirmed_.reset();
        return taken;
    }

    uint32_t link_drops() const { return diagnostics_.link_drops; }

   private:
    Status reply(const uint8_t* frame, int bytes) { return channel_.reply(frame, bytes); }
    template <int Bytes, class Fill>
    void reply_cbor(link::Command command, Fill&& fill) {
        uint8_t frame[Bytes];
        cbor::Writer writer(frame, Bytes);
        writer.add_code(link::kCommandKey, command);
        fill(writer);
        (void)reply(frame, writer.finish());
    }
    void acknowledge(bool accepted, std::optional<link::Reason> reason = std::nullopt) {
        channel_.acknowledge(accepted, reason);
    }
    void refuse(link::Reason reason) { acknowledge(false, reason); }
    void refuse_or_owe(link::Reason reason);
    void refuse_too_wide() { channel_.refuse_too_wide(); }
    bool prompt_refused();
    void forget_peer(const events::Peer& peer);
    void forget_holder();
    bool reserve_staging();
    void release_staging();
    void close_upload_window();
    void close_upload_if_unheld() {
        if (!install_held_ && !install_committed_) close_upload_window();
    }
    template <class Field>
    void set_and_push(Field& field, const Field& value) {
        if (value == field) return;
        field = value;
        if (policy_.push_airborne_status && link_up()) push_status();
    }
    void confirm_action(Action action, link::Reason reason, bool close_upload = false);
    void stage(Pending pending, link::Reason reason);
    void send_config();
    void send_aircraft(const cbor::Reader& frame);
    void send_status();
    void send_station_status();
    void send_defaults();
    void push_status();
    int format_status(uint8_t* out, int capacity, std::optional<uint32_t> revision = std::nullopt);
    bool aircraft_changed() const {
        return told_revision_ && store_.aircraft_revision() != told_revision_;
    }
    void send_timing();
    void send_flash();
    void send_radio();
    void send_update();
    void send_install_report();
    void send_protocols();
    void send_identity(const events::Peer& peer);
    bool carries(comms::RadioProtocol protocol) const;
    void push_update(const events::Peer& peer);
    int format_update(uint8_t* out, int capacity);
    void send_diagnostics();
    bool answers(link::Command command) const;
    void challenge();
    void register_unit(const cbor::Reader& frame);
    void send_registration();
    void attest(const cbor::Reader& frame);
    bool running_version_text(char* out, size_t capacity) const;
    bool identity_refused_in_flight();
    void unlock(const cbor::Reader& frame);
    void browser_challenge();
    void trust_browser(const cbor::Reader& frame);
    void send_browser(const cbor::Reader& frame);
    void forget_browser(const cbor::Reader& frame);
    void remember_browser();
    bool trusted_browser() const { return browsers_.trusts(channel_.claim().peer()); }
    void request_firmware(const cbor::Reader& frame);
    void stage_settings(const events::RxFrame& frame);
    void choose_channel(const cbor::Reader& frame);
    void write_channel(cbor::Writer& writer) const;
    void answer_prompt_request(link::Command command, const cbor::Reader& frame);
    void request_capture(const cbor::Reader& frame);
    void request_pairing(const cbor::Reader& frame);
    void start_pairing(uint16_t tag);
    void deliver_pairing_ack(const events::Peer& peer, bool accepted, link::Reason reason);
    void flush_pairing_acks();
    void drop_pairing_acks_for(const events::Peer& peer);
    void note_upload_finished();
    void install_received_image();
    void refuse_landing(link::Reason reason);
    void open_upload_window();
    void apply_settings(const cbor::Reader& frame, bool remember = true);
    bool in_flight() const { return flight_state_ == flight::FlightState::Airborne; }
    bool wired_ground() const { return !in_flight() && channel_.is_wired(channel_.claim().peer()); }
    bool activated() const { return identity_ != nullptr && identity_->activated(); }
    bool register_exempt() const { return pending_ == Pending::Register && !activated(); }
    bool prompt_allowed() const { return prompt_allowed_in(flight_state_); }

    static_assert(comms::ConfigChannel::kHeldFrameBytes >=
                      comms::IdentityLink::kRegistrationFrameBytes,
                  "a registration frame must be holdable");

    ConfigPolicy policy_{};
    ConfigHooks* hooks_{nullptr};
    std::optional<uint32_t> capabilities_{};
    std::optional<bool> settings_writable_override_{};
    std::optional<bool> swap_powered_override_{};
    comms::Diagnostics diagnostics_{};
    comms::ConfigChannel channel_;
    SettingsStore& store_;
    ports::Dfu* dfu_;
    const timing::SlotTimingStatistics* timing_statistics_;
    const timing::DurableWriteWindow* durable_writes_{nullptr};
    comms::IdentityLink* identity_{nullptr};
    comms::BrowserLink browsers_{};
    bool browsers_dirty_{false};
    flight::FlightState flight_state_{flight::FlightState::Unknown};
    bool supply_warned_{false};
    bool went_dark_flat_{false};
    comms::BravoState bravo_{comms::BravoState::Unpaired};
    std::optional<comms::OwnTransponderHeard> own_transponder_{};
    std::optional<uint32_t> own_flarm_{};
    timing::NoTx no_tx_{timing::NoTx::None};
    bool status_push_due_{false};
    std::optional<uint32_t> told_revision_{};
    std::optional<Action> confirmed_{};
    events::Peer log_erase_peer_{0, 0};
    bool serves_captures_{false};
    bool serves_screen_test_{false};
    bool serves_usb_link_{false};
    bool alarm_standing_{false};
    comms::ScreenTestStep screen_test_{comms::ScreenTestStep::None};
    bool capture_available_{false};
    bool capture_armed_{false};
    comms::CaptureProfile staged_capture_{comms::CaptureProfile::Stop};
    PairingSide pairing_side_{PairingSide::None};
    std::optional<uint16_t> paired_tag_{};
    std::optional<uint16_t> pair_requested_{};
    uint16_t staged_pair_tag_{0};
    std::optional<events::Peer> pairing_peer_{};
    struct PairingAck {
        events::Peer peer{0, 0};
        bool accepted{false};
        link::Reason reason{link::Reason::Cancelled};
    };
    static constexpr int kMaxPairingAcks = 3;
    std::array<PairingAck, kMaxPairingAcks> pairing_acks_{};
    int pairing_ack_count_{0};
    Pending pending_{Pending::None};
    bool refused_on_device_{false};
    bool prompt_enrolls_{false};
    bool settings_dirty_{false};
    bool upload_window_open_{false};
    bool staging_reserved_{false};
    bool install_committed_{false};
    std::optional<link::Reason> refusal_owed_{};
    events::Peer upload_peer_{0, 0};
    bool install_held_{false};
    uint32_t upload_window_opened_ms_{0};
    uint32_t pending_since_ms_{0};
    uint32_t prompts_staged_{0};
    ports::ImageVersion requested_version_{};
    ports::ImageVersion approved_version_{};
    char prompt_detail_[kPromptDetailBytes]{};
    uint8_t pending_set_frame_[sizeof(events::RxFrame::data)]{};
    int pending_set_bytes_{0};
    dfu::ImageState image_state_{dfu::ImageState::Confirmed};
    dfu::UpdateRecord update_record_{};
    const dfu::InstallReport* install_report_{nullptr};
    std::optional<dfu::Landing> landing_{};
    settings::Fallback settings_fallback_{settings::Fallback::None};
    dfu::HubImageReport hub_image_{};
    dfu::Product product_{dfu::Product::Go};
    identity::Variant variant_{identity::Variant::Standard};
    std::optional<PanelId> panel_id_{};
    std::span<const comms::RadioProtocol> radio_protocols_{};
    dfu::ChannelChoice firmware_channel_{};

    static constexpr uint32_t kUploadWindowMs = 10u * 60u * 1000u;
};

}

#endif
