#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_SERVICES_SCREEN_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_SERVICES_SCREEN_H

#include <optional>

#include "core/diagnostics/payload.h"
#include "core/flight/state.h"
#include "core/power/cable.h"
#include "core/power/duty.h"
#include "core/power/wake.h"
#include "core/units/units.h"
#include "ports/dfu.h"
#include "products/common/prompt_answer.h"
#include "products/common/services/alarm.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/input/controls.h"
#include "products/skyblip_go/pages/activation.h"
#include "products/skyblip_go/pages/bravo.h"
#include "products/skyblip_go/pages/bravo_corner.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/gmeter.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/pages/nearby.h"
#include "products/skyblip_go/pages/page.h"
#include "products/skyblip_go/pages/radar.h"
#include "products/skyblip_go/pages/radio_log.h"
#include "products/skyblip_go/pages/rf_check.h"
#include "products/skyblip_go/pages/satellites.h"
#include "products/skyblip_go/pages/self_test.h"
#include "products/skyblip_go/pages/sixpack.h"
#include "products/skyblip_go/pages/status.h"
#include "products/skyblip_go/services/bravo.h"
#include "products/skyblip_go/services/screen_test.h"
#include "runtime/service.h"

namespace skyblip::go {

enum class Mode : uint8_t { Page = 0, Menu = 1 };

class ScreenService : public runtime::Service {
   public:
    static constexpr uint32_t kRenderPeriodMs = 1000;
    static constexpr uint32_t kPresentFloorMs = 1000;
    static constexpr uint32_t kRedriveAfterChangeMs = 10000;
    static constexpr uint32_t kRailsHoldMs = 5000;
    static constexpr uint32_t kLockedRedrawWindowStartMs = 600;
    static constexpr uint32_t kLockedRedrawWindowEndMs = 800;

    static constexpr uint32_t kRecordPeriodMs = kRenderPeriodMs;

    static constexpr int16_t kRefreshCeilingDeciCelsius = 500;

    static constexpr traffic::Level kAlarmTakesGlass = traffic::Level::Advisory;

    ScreenService(runtime::Context& context, Settings& settings, common::ConfigService& config,
                  common::AlarmService& alarm, const SelfTestSnapshot& self_test,
                  BravoService& bravo, parts::Ssd1681* panel = nullptr)
        : runtime::Service(context),
          settings_(settings),
          config_(config),
          alarm_(alarm),
          self_test_(self_test),
          bravo_(bravo),
          screen_test_(context, panel) {}

    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

    void next_page();
    Page next_fitted_page(Page from) const;
    bool sensor_fitted(Page page) const;
    void set_backlight(ports::Backlight level);
    void set_power(bool on);
    void settle_park(uint32_t now_ms);
    void sleep_panel(uint32_t now_ms);
    void park_for_install();
    void park_for_recovery(ports::RecoveryPath path);
    void park_for_stow();
    void park_for_off();
    void park_for_flat_cell();
    void park_for_low_cell();
    void present_self_test();
    void set_range_step(int step) {
        settings_.range_step = static_cast<uint8_t>(clamped_range_step(step));
        dirty_ = true;
    }

    enum class Thermal : uint8_t { Refresh, Hold };
    Thermal thermal() const;

    Page page() const { return page_; }
    Mode mode() const { return mode_; }
    common::Pending prompt() const { return prompt_; }
    const MenuEditor& editor() const { return editor_; }
    MenuRow menu_focus() const { return editor_.focus(settings_); }
    int range_step() const { return settings_.range_step; }
    ports::Backlight backlight() const { return backlight_; }
    bool powered() const { return powered_; }
    bool parking() const { return park_ != ParkStep::None; }
    power::CellOnGlass cell_on_glass() const { return cell_on_glass_; }
    const Glass& framebuffer() const { return framebuffer_; }
    enum class Notice : uint8_t { BravoForgot, BravoAsks, NewAircraft, NewFlarm };

    bool noticing() const { return notice_; }
    Notice notice() const { return notice_kind_; }
    NoticeOffer notice_offer() const;
    const BravoPage& bravo_page() const { return bravo_page_; }
    void mark_dirty() { dirty_ = true; }
    const ScreenTest& screen_test() const { return screen_test_; }

   private:
    void render(uint32_t now_ms);
    bool run_screen_test(uint32_t now_ms);
    bool screen_test_wanted() const;
    std::optional<diagnostics::ScreenTestOutcome> screen_test_halt() const;
    void retake_glass();
    bool on_bravo_page() const { return mode_ == Mode::Page && page_ == Page::Bravo; }
    BravoView bravo_view() const;
    uint32_t bravo_seconds_left(const BravoView& view, uint32_t now_ms) const;
    uint32_t notice_ceiling_ms() const {
        if (notice_kind_ == Notice::NewAircraft || notice_kind_ == Notice::NewFlarm)
            return kAskCeilingMs;
        if (notice_kind_ == Notice::BravoAsks) return BravoService::kAnswerCeilingMs;
        return MenuEditor::kIdleReturnHoldMs;
    }
    void act_on_bravo(BravoAction action, uint32_t now_ms);
    void step_bravo(uint32_t now_ms);
    void show_link_pairing(uint32_t now_ms);
    void sync_notice(uint32_t now_ms);
    bool proposal_gone() const;
    void open_notice(Notice kind, uint32_t now_ms);
    bool close_notice();
    Detected detected() const;
    Detected detected_to_store(const Detected& shown) const;
    bool new_aircraft(const Detected& detected) const;
    bool notice_read(uint32_t now_ms) const;
    bool offer_on_glass();
    void use_noticed_aircraft();
    FlarmDetected flarm_detected() const;
    FlarmDetected flarm_to_store(const FlarmDetected& shown) const;
    bool new_flarm(const FlarmDetected& detected) const;
    std::optional<uint32_t> transponder_heard() const;
    void use_noticed_flarm();
    bool clear_read(uint32_t now_ms) const;
    bool prompt_read(uint32_t now_ms) const;
    void change_screen();
    void draw_prompt(uint32_t now_ms);
    void draw_menu_page(uint32_t now_ms);
    NearbyGo nearby_go() const;
    const SelfTestPart* self_test_now();
    NearbyBravo nearby_bravo() const;
    BravoCorner bravo_corner() const;
    timing::NoTx no_tx_for(Page page) const;
    traffic::BearinglessRanking rank_bearingless(bool plotted);
    void enter_menu(uint32_t now_ms);
    void leave_menu();
    void page_forward(uint32_t now_ms);
    void show_radar();
    void show_page(Page page);
    void handle_input(uint32_t now_ms);
    void sync_receiving();
    void record_contact(const events::ContactEvent& event, Gesture gesture, uint32_t now_ms);
    void record_screen(uint32_t now_ms);
    uint32_t microseconds_since(uint64_t began_us) const;
    void obey(Gesture gesture, uint32_t now_ms);
    void tap(uint32_t now_ms);
    void long_touch();
    void press(uint32_t now_ms);
    void sync_editor(uint32_t now_ms);
    void step_editor(uint32_t now_ms);
    MenuValues menu_values() const;
    void close_prompt(bool accepted);
    enum class Change : uint8_t { None, Asked, Wiped };
    bool refresh_allowed() const;
    void wipe_glass(uint32_t now_ms);
    void paint_black(uint32_t now_ms);
    bool may_present_park_frame() const;
    enum class ParkFrame : uint8_t { Wordmark, Installing, Recovery, Blank, FlatCell, LowCell };
    enum class ParkStep : uint8_t { None, Wipe, Frame, Sleep };
    void park(ParkFrame frame);
    static bool worn_powered_off(ParkFrame frame);
    void draw_park_frame(ParkFrame frame);
    void draw_parked_cell(const BodyLine* said, int count);
    void note_presented(uint32_t now_ms);
    void count_refresh(ports::Refresh mode);
    void accrue_backlight(uint32_t now_ms);

    int32_t climb_fpm() const {
        return to_feet_per_minute(MillimetresPerSecond(context_.state.indicated.climb_mm_s)).value;
    }

    bool climb_measured() const {
        return context_.state.own.climb_valid &&
               (context_.state.own.fix_valid || context_.state.barometer.active);
    }

    bool showing_sky() const {
        return powered_ && mode_ == Mode::Page && page_ == Page::Satellites &&
               ports::has(context_.roles.capabilities, ports::Capability::Display);
    }

    bool showing_radar() const { return mode_ == Mode::Page && page_ == Page::Radar; }

    bool answering() const { return prompt_ != common::Pending::None; }
    bool panel_ready(uint32_t now_ms);
    void rest_rails(uint32_t now_ms);
    ports::Refresh routine_refresh(bool redrive);
    bool unit_activated();

    bool alarm_takes_glass() const {
        return context_.state.alarm_undismissed >= kAlarmTakesGlass && !diagnostics_on_glass();
    }

    bool diagnostics_on_glass() const {
        return mode_ == Mode::Menu ? diagnostics_menu(editor_.page()) : diagnostic(page_);
    }

    bool alarm_stands() const { return context_.state.alarm_undismissed != traffic::Level::None; }

    void flash_alarm();

    bool receiver_listening() const {
        return ports::has(context_.roles.capabilities, ports::Capability::Rf) &&
               context_.state.activation.address().has_value();
    }

    bool taxiing() const {
        return context_.state.own.fix_valid && !context_.state.flight.running &&
               context_.state.flight.rolling;
    }

    bool battery_low() const { return power::needs_charge(context_.state.power.level); }
    std::optional<uint8_t> off_in_min() const {
        if (!context_.state.power.cable_off_in_ms) return std::nullopt;
        return power::off_in_min(*context_.state.power.cable_off_in_ms);
    }
    std::optional<model::Ownship> plotted_own(uint32_t now_ms) const;

    Settings& settings_;
    common::ConfigService& config_;
    common::AlarmService& alarm_;
    const SelfTestSnapshot& self_test_;
    SelfTestPart self_test_rows_[kSelfTestRows]{};
    BravoService& bravo_;
    ScreenTest screen_test_;
    bool full_owed_{false};
    BravoPage bravo_page_{};
    uint32_t notice_since_ms_{0};
    Notice notice_kind_{Notice::BravoForgot};
    bool notice_{false};
    Detected noticed_aircraft_{};
    bool aircraft_noticed_{false};
    FlarmDetected noticed_flarm_{};
    bool flarm_noticed_{false};
    bool notice_on_glass_{false};
    uint32_t notice_on_glass_since_ms_{0};

    struct Drawn {
        bool notice{false};
        Detected detected{};
        FlarmDetected flarm{};
        bool clearing{false};
        NoticeShown offer{};
    };
    Drawn drawn_{};
    Drawn on_glass_{};
    uint32_t clear_on_glass_since_ms_{0};
    common::Pending prompt_{common::Pending::None};
    uint32_t prompts_staged_{0};
    Controls controls_{};
    common::PromptAnswer answer_{};
    MenuEditor editor_{};

    bool prompt_on_glass_{false};
    uint32_t prompt_on_glass_since_ms_{0};
    bool receiving_{false};
    std::optional<bool> activated_{};

    Glass framebuffer_{};
    uint32_t presented_crc_{0};
    RadarTarget targets_[kMaxRadarTargets]{};
    traffic::RangeRow nearby_rows_[kNearbyRows]{};
    radio::SignalEmitter rf_check_rows_[kRfCheckRows]{};
    traffic::BearinglessRow bearingless_rows_[kBearinglessShown]{};
    Page page_{Page::Radar};
    Mode mode_{Mode::Page};
    uint32_t last_tick_ms_{0};
    uint32_t screen_since_ms_{0};
    uint32_t recorded_ms_{0};
    uint32_t contact_edge_ms_[2]{};
    uint32_t last_render_ms_{0};
    uint32_t render_us_{0};
    uint32_t present_us_{0};
    uint32_t last_present_ms_{0};
    std::optional<uint32_t> redrive_owed_since_ms_{};
    traffic::Level last_alarm_undismissed_{traffic::Level::None};
    bool alarm_flash_{false};
    bool dirty_{true};
    Change change_{Change::Asked};
    bool presented_once_{false};
    ParkStep park_{ParkStep::None};
    bool panel_waiting_{false};
    ParkFrame park_frame_{ParkFrame::Wordmark};
    ports::RecoveryPath recovery_path_{ports::RecoveryPath::Rebooted};
    power::CellOnGlass cell_on_glass_{power::CellOnGlass::None};
    power::OnTime lit_{};
    ports::Backlight backlight_{ports::Backlight::Off};
    bool powered_{true};
};

}

#endif
