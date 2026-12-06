#ifndef SKYBLIP_TEST_SUPPORT_SCREEN_RIG_H
#define SKYBLIP_TEST_SUPPORT_SCREEN_RIG_H

#include "boards/lilygo/t_echo_plus/log_flash.h"
#include "core/events/input.h"
#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "hardware/platform/host/clock.h"
#include "hardware/platform/host/identity.h"
#include "hardware/platform/host/random.h"
#include "ports/null.h"
#include "products/common/services/alarm.h"
#include "products/common/services/capture.h"
#include "products/skyblip_go/capture_settings.h"
#include "products/skyblip_go/flash_window.h"
#include "products/skyblip_go/services/screen.h"
#include "products/skyblip_go/settings_store.h"

using namespace skyblip;

namespace {

struct ScreenRig {
    models::Ssd1681 chip;
    parts::Ssd1681 epd{chip, chip, chip, chip, chip.dc_pin, chip.reset_pin, chip.busy_pin};
    platform::host::Clock clock;
    ports::NullRoles null;
    platform::host::Identity identity{platform::host::Identity::kSerial};
    platform::host::Random random{};
    ports::Roles roles{clock,
                       null.rf,
                       null.link,
                       epd,
                       null.key_value,
                       null.log_flash,
                       null.annunciator,
                       null.dfu,
                       null.die_temperature,
                       null.indicator,
                       null.gnss,
                       identity,
                       random};
    bus::GoBus bus{};
    bus::State state{};
    diagnostics::Recorder recorder{};
    runtime::Context context{roles, bus, state, recorder};
    go::Settings settings{};
    go::SettingsStore store{settings, state.activation, state.own_transponder, state.aboard};
    common::ConfigService config{null.link, store};
    go::SelfTestSnapshot self_test{};
    common::AlarmService alarm_service{context, common::AlarmSettings{settings.alarm}};
    store::SectorSlots<boards::t_echo_plus::kLogSectors> log_sectors{};
    common::RecordPool pool{context, go::book_flash_in_dwell, log_sectors.table()};
    common::RecordStore capture_store{pool, store::SectorOwner::Diagnostics};
    common::RecordStore flights_store{pool, store::SectorOwner::Flights};
    go::CaptureSettings capture_settings{settings};
    common::CaptureService capture{context, capture_store, flights_store, capture_settings, config};
    go::BravoService bravo{context,      settings,           config,
                           null.central, bus.central_events, alarm_service};
    go::ScreenService screen{context, settings, config, alarm_service, self_test, bravo, &epd};

    ScreenRig() {
        chip.attach_clock(clock);
        roles.capabilities = ports::Capability::Display;
        state.activation.serial = platform::host::Identity::kSerial;
        state.own.fix_valid = true;
        state.own.satellites = 9;
        state.flight.time_valid = true;
        epd.begin();
    }

    uint32_t now_ms{0};

    void tick(uint32_t at_ms) {
        clock.set_milliseconds(at_ms);
        screen.tick(at_ms);
    }

    void run_seconds(int seconds) {
        for (int i = 0; i < seconds; i++) tick(now_ms += 1000);
    }

    void churn(int seconds) { churn_at(1000, seconds); }

    void churn_at(uint32_t step_ms, int times) {
        for (int i = 0; i < times; i++) {
            state.flight.seconds += 60;
            tick(now_ms += step_ms);
        }
    }

    bool glass_all_black() const {
        return chip.framebuffer().count_black() == go::kGlassWidth * go::kGlassHeight;
    }

    void long_touch() {
        bus.input.push(events::ContactEvent{events::Contact::Pad, true, now_ms});
        tick(now_ms += 100);
        tick(now_ms += go::Controls::kLongTouchHoldMs);
        bus.input.push(events::ContactEvent{events::Contact::Pad, false, now_ms});
        tick(now_ms += 100);
    }

    void press() {
        bus.input.push(events::ContactEvent{events::Contact::Button, true, now_ms});
        tick(now_ms += 100);
        bus.input.push(events::ContactEvent{events::Contact::Button, false, now_ms});
        tick(now_ms += 100);
    }

    void tap() {
        bus.input.push(events::ContactEvent{events::Contact::Pad, true, now_ms});
        tick(now_ms += 100);
        bus.input.push(events::ContactEvent{events::Contact::Pad, false, now_ms});
        tick(now_ms += 100);
    }

    void walk_to(go::MenuRow row) {
        for (int i = 0; i < 2 * go::kMenuLines && screen.menu_focus() != row; i++) tap();
    }

    void show(go::Page page) {
        for (int i = 0; i < go::kPageCount && screen.page() != go::menu_owner(page); i++) tap();
        if (go::walked(page)) return;
        press();
        if (go::menu_owner(page) == go::Page::Radar) {
            walk_to(go::MenuRow::Setup);
            press();
        }
        for (int i = 0; i < 2 * go::kMenuLines && go::page_behind(screen.menu_focus()) != page; i++)
            tap();
        press();
    }

    void alarm(traffic::Level level) {
        state.alarm_level = level;
        state.alarm_undismissed = level;
    }

    void dismiss() {
        state.alarm_undismissed = traffic::Level::None;
        for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
            traffic::Target* target = state.traffic.at(i);
            if (target && target->used) target->alarm_dismissed = true;
        }
    }

    void threat(traffic::Level level, int32_t north_m, int32_t east_m, uint32_t at_ms) {
        model::AircraftObservation observation{};
        observation.address = kThreatAddress;
        observation.address_mapping_table = kThreatAddressMappingTable;
        observation.position_valid = true;
        observation.latitude_1e7 =
            state.own.latitude_1e7 + static_cast<int32_t>(int64_t(north_m) * 1000000 / 11132);
        observation.longitude_1e7 =
            state.own.longitude_1e7 + static_cast<int32_t>(int64_t(east_m) * 1000000 / 11132);
        observation.altitude_m = to_metres(Millimetres(state.own.altitude_hae_mm)).value;
        observation.received.at_s = at_ms / 1000;
        observation.at_ms = at_ms;
        observation.source = model::Source::AdslDirect;
        state.traffic.update(observation, at_ms / 1000);
        const int at = state.traffic.find(kThreatAddressMappingTable, kThreatAddress);
        REQUIRE(at >= 0);
        state.traffic.at(at)->alarm_level = level;
        alarm(level);
    }

    static constexpr uint32_t kThreatAddress = 0x424242;
    static constexpr uint8_t kThreatAddressMappingTable = 6;

    void die_temperature(int16_t die_dc) {
        state.power.die_dc = die_dc;
        state.power.die_valid = true;
    }
};

}

#endif
