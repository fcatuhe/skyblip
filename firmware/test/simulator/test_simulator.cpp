#include <algorithm>
#include <cstdlib>
#include <string>

#include "core/events/link.h"
#include "core/flight/atmosphere.h"
#include "core/indication/lamp.h"
#include "core/model/aircraft.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/recovery.h"
#include "simulator/simulator.h"

using namespace skyblip;

namespace {

void run(simulator::Simulator& simulator, uint32_t from_ms, uint32_t to_ms) {
    for (uint32_t now_ms = from_ms; now_ms <= to_ms; now_ms += simulator::Simulator::kStepMs)
        simulator.step(now_ms);
}

uint32_t press(simulator::Simulator& simulator, uint32_t now_ms) {
    simulator.world().press_button();
    for (int i = 0; i < 5; i++) {
        simulator.step(now_ms);
        now_ms += 40;
    }
    return now_ms;
}

uint32_t tap(simulator::Simulator& simulator, uint32_t now_ms) {
    simulator.world().tap_pad();
    for (int i = 0; i < 5; i++) {
        simulator.step(now_ms);
        now_ms += 40;
    }
    return now_ms;
}

uint32_t show_satellites(simulator::Simulator& simulator, uint32_t now_ms) {
    for (int i = 0; i < go::kPageCount && simulator.product().screen().page() != go::Page::Nearby;
         i++)
        now_ms = tap(simulator, now_ms);
    now_ms = press(simulator, now_ms);
    const go::Menu menu = go::menu_for(go::Page::Nearby);
    for (int i = 0;
         i < menu.row_count &&
         go::page_behind(simulator.product().screen().menu_focus()) != go::Page::Satellites;
         i++)
        now_ms = tap(simulator, now_ms);
    return press(simulator, now_ms);
}

bool glass_is(const ui::Canvas& glass, const ui::Canvas& expected) {
    for (int y = 0; y < go::kGlassHeight; y++)
        for (int x = 0; x < go::kGlassWidth; x++)
            if (glass.get_pixel(x, y) != expected.get_pixel(x, y)) return false;
    return true;
}

}

TEST_CASE("simulator: simulated GNSS drives own-ship state via the real NMEA parser") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_satellites(11);
    simulator.world().set_altitude_m(1500);
    simulator.world().set_speed_kt(50);
    simulator.world().set_track_deg(90);
    simulator.world().gnss().latitude_1e7 = 485000000;
    simulator.world().gnss().longitude_1e7 = 85000000;

    run(simulator, 0, 3000);

    CHECK(simulator.product().state().own.fix_valid);
    CHECK(simulator.product().state().own.utc_valid);
    CHECK(int(simulator.product().state().own.satellites) == 11);
    CHECK(simulator.product().state().own.altitude_hae_mm == 1500000);
    CHECK(simulator.product().state().own.track_cdeg == 9000);
    CHECK(simulator.product().state().own.speed_mm_s > 25000);
    CHECK(simulator.product().state().own.latitude_1e7 > 484000000);
    CHECK(simulator.product().state().own.longitude_1e7 > 85000000);
}

TEST_CASE("simulator: losing the fix clears own-ship validity (fail closed)") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    REQUIRE(simulator.product().state().own.fix_valid);

    simulator.world().set_fix(false);
    run(simulator, 2000, 5000);
    CHECK_FALSE(simulator.product().state().own.fix_valid);
}

TEST_CASE("simulator: a virtual aircraft arrives as a real ADS-L frame and enters traffic" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    REQUIRE(simulator.product().state().own.fix_valid);
    CHECK(simulator.product().state().traffic.count() == 0);

    simulator.world().add_aircraft(2000, 0, 0);
    run(simulator, 2000, 6000);

    CHECK(simulator.product().state().air.rx_ok > 0);
    CHECK(simulator.product().state().air.rx_bad == 0);
    CHECK(simulator.product().state().traffic.count() >= 1);
}

TEST_CASE("simulator: an aircraft that names itself is named on the device" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    const int index = simulator.world().add_aircraft(2000, 0, 0);
    REQUIRE(index >= 0);
    simulator.world().name_aircraft(index, "D-KXYZ");
    const uint32_t address = simulator.world().aircraft_at(index)->address;

    run(simulator, 2000, 26000);

    CHECK(simulator.product().state().air.rx_named > 0);
    REQUIRE(simulator.product().state().callsigns.find(6, address) != nullptr);
    CHECK(std::string(simulator.product().state().callsigns.find(6, address)) == "D-KXYZ");
}

TEST_CASE("simulator: a relayed uplink aircraft with a callsign is named on the device" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    const int index = simulator.world().add_aircraft(4000, 1500, 200, 45, 90, -1, -1,
                                                     protocol::System::AdslUplink);
    REQUIRE(index >= 0);
    simulator.world().name_aircraft(index, "F-CBAY");
    const uint32_t address = simulator.world().aircraft_at(index)->address;

    run(simulator, 2000, 12000);

    const int slot = simulator.product().state().traffic.find(adsl::kAddressTableFlarm, address);
    REQUIRE(slot >= 0);
    CHECK(simulator.product().state().traffic.at(slot)->observation.source ==
          model::Source::AdslUplink);
    REQUIRE(simulator.product().state().callsigns.find(adsl::kAddressTableFlarm, address) !=
            nullptr);
    CHECK(std::string(simulator.product().state().callsigns.find(adsl::kAddressTableFlarm,
                                                                 address)) == "F-CBAY");
}

TEST_CASE("simulator: a climbing aircraft broadcasts its rate and gains height as it flies") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);

    simulator.world().add_aircraft(2000, 0, 0, 30, 180, -1, -1, protocol::System::AdslDirect, 0, 3);
    run(simulator, 2000, 8000);

    const traffic::Target* target = nullptr;
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* candidate = simulator.product().state().traffic.at(i);
        if (candidate != nullptr && candidate->used) target = candidate;
    }
    REQUIRE(target != nullptr);
    CHECK(target->observation.climb_valid);
    CHECK(int(target->observation.climb_e8) == 24);

    const int32_t was = target->observation.altitude_m;
    run(simulator, 8000, 18000);
    CHECK(target->observation.altitude_m > was + 20);
    CHECK(simulator.world().aircraft_at(0)->up_m > 40);
}

TEST_CASE("simulator: traffic reporting no climb holds its level while own-ship climbs past") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().add_aircraft(2000, 0, 0);
    run(simulator, 0, 6000);

    const traffic::Target* target = simulator.product().state().traffic.at(0);
    REQUIRE(target != nullptr);
    const int32_t level_at = target->observation.altitude_m;
    const int32_t own_at =
        to_metres(Millimetres(simulator.product().state().own.altitude_hae_mm)).value;

    simulator.world().set_climb_mm_s(5000);
    run(simulator, 6000, 16000);

    CHECK(to_metres(Millimetres(simulator.product().state().own.altitude_hae_mm)).value >
          own_at + 40);
    CHECK(target->observation.altitude_m < level_at + 10);
    CHECK(target->observation.altitude_m > level_at - 10);
}

TEST_CASE("simulator: a converging aircraft raises the collision alarm and buzzer" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    REQUIRE(simulator.product().state().own.fix_valid);
    CHECK(int(simulator.buzzer_level()) == 0);

    simulator.world().add_threat();
    run(simulator, 2000, 6000);

    CHECK(simulator.product().state().traffic.count() >= 1);
    CHECK(int(simulator.announcing_level()) > 0);
}

TEST_CASE("simulator: clearing traffic empties the table and silences the alarm") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    simulator.world().add_threat();
    run(simulator, 2000, 6000);
    REQUIRE(simulator.product().state().traffic.count() >= 1);

    simulator.world().clear_aircraft();
    run(simulator, 6000, 42000);
    CHECK(simulator.product().state().traffic.count() == 0);
    CHECK(int(simulator.buzzer_level()) == 0);
}

TEST_CASE("simulator: removing one aircraft silences it alone and frees its slot") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    simulator.world().add_aircraft(2000, 0, 0);
    const int leaving = simulator.world().add_aircraft(0, 2000, 0);
    run(simulator, 2000, 6000);
    REQUIRE(simulator.product().state().traffic.count() == 2);

    simulator.world().remove_aircraft(leaving);
    run(simulator, 6000, 42000);
    CHECK(simulator.product().state().traffic.count() == 1);
    CHECK(simulator.world().aircraft_count() == 1);
    CHECK(simulator.world().add_aircraft(0, -2000, 0) == leaving);
}

TEST_CASE("simulator: every page renders ink to the panel") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().add_aircraft(1500, 500, 50);
    run(simulator, 0, 2500);

    uint32_t now_ms = 2500;
    for (int i = 0; i < static_cast<int>(go::Page::kCount); i++) {
        run(simulator, now_ms, now_ms + 1000);
        now_ms += 1000;
        CHECK(simulator.panel().count_black() > 20);
        now_ms = tap(simulator, now_ms);
    }
    CHECK(simulator.present_count() > 0);
}

TEST_CASE("simulator: a modelled turn deflects the six-pack turn coordinator") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(100);
    simulator.world().set_track_deg(0);
    run(simulator, 0, 2000);
    uint32_t page_now_ms = 2000;
    page_now_ms = tap(simulator, page_now_ms);
    page_now_ms = tap(simulator, page_now_ms);
    run(simulator, page_now_ms, page_now_ms + 2000);
    REQUIRE(simulator.product().screen().page() == go::Page::SixPack);
    const parts::Ssd1681Glass level = simulator.panel();

    uint32_t now_ms = page_now_ms + 2000;
    for (int i = 1; i <= 4; i++) {
        simulator.world().set_track_deg(i * 3);
        run(simulator, now_ms, now_ms + 1000);
        now_ms += 1000;
    }

    int diff = 0;
    for (int y = 109; y <= 167; y++)
        for (int x = 5; x <= 63; x++)
            if (level.get_pixel(x, y) != simulator.panel().get_pixel(x, y)) diff++;
    CHECK(diff > 10);
}

TEST_CASE("simulator: a modelled climb reaches own-ship state through the barometer") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_altitude_m(1000);
    simulator.world().set_climb_mm_s(3000);
    run(simulator, 0, 6000);

    CHECK(simulator.product().state().own.climb_mm_s > 2000);
    CHECK(simulator.product().state().own.climb_mm_s < 4000);
    CHECK(simulator.world().barometer().pressure_mpa() < flight::kIsaSeaLevelPa * 1000);

    simulator.world().set_climb_mm_s(-3000);
    run(simulator, 6000, 14000);
    CHECK(simulator.product().state().own.climb_mm_s < 0);
}

TEST_CASE("simulator: a turn and a climb held steady are published steady") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_turn_dps(3.0);
    simulator.world().set_climb_mm_s(1524);
    simulator.world().set_speed_kt(60);
    run(simulator, 0, 10000);

    int32_t worst_turn = 0;
    int32_t worst_fpm = 0;
    int32_t worst_kt = 0;
    for (uint32_t now_ms = 10000; now_ms <= 30000; now_ms += simulator::Simulator::kStepMs) {
        simulator.step(now_ms);
        const model::Ownship& own = simulator.product().state().own;
        worst_turn = std::max(worst_turn, std::abs(own.turn_cdps - 300));
        worst_fpm = std::max(
            worst_fpm,
            std::abs(to_feet_per_minute(MillimetresPerSecond(own.climb_mm_s)).value - 300));
        worst_kt =
            std::max(worst_kt, std::abs(to_knots(MillimetresPerSecond(own.speed_mm_s)).value - 60));
    }
    CHECK(worst_turn <= 10);
    CHECK(worst_fpm <= 6);
    CHECK(worst_kt == 0);
}

TEST_CASE("simulator: an aircraft entering the window buzzes and vibrates") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    REQUIRE(simulator.product().state().own.fix_valid);
    REQUIRE(simulator.platform().annunciator().motor_starts() == 0);

    simulator.world().add_aircraft(6000, 0, 0, 20, 90);
    run(simulator, 2000, 5000);
    REQUIRE(simulator.announcing_level() == traffic::Level::None);
    CHECK(simulator.platform().annunciator().motor_starts() == 0);

    simulator.world().add_threat();
    run(simulator, 5000, 9000);
    REQUIRE(simulator.announcing_level() == traffic::Level::Advisory);
    CHECK(simulator.platform().annunciator().motor_starts() >= 1);
    CHECK(simulator.platform().annunciator().guard_cuts() == 0);
}

TEST_CASE("simulator: a threat going away does not buzz the motor again") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    simulator.world().add_threat();
    uint8_t loudest = 0;
    for (uint32_t now_ms = 2000; now_ms <= 6000; now_ms += simulator::Simulator::kStepMs) {
        simulator.step(now_ms);
        if (simulator.buzzer_level() > loudest) loudest = simulator.buzzer_level();
    }
    REQUIRE(loudest >= 1);
    REQUIRE(simulator.platform().annunciator().motor_starts() >= 1);

    const uint32_t pulses = simulator.platform().annunciator().motor_starts();
    simulator.world().clear_aircraft();
    run(simulator, 6000, 40000);
    CHECK(simulator.buzzer_level() == 0);
    CHECK(simulator.platform().annunciator().motor_starts() == pulses);
    CHECK(simulator.platform().annunciator().guard_cuts() == 0);
}

TEST_CASE("simulator: a phone connects, the gauge pushes, the phone leaves and it stops") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_battery_mv(4050);
    run(simulator, 0, 4000);
    REQUIRE_FALSE(simulator.companion_connected());

    simulator.world().connect_companion();
    run(simulator, 4000, 4200);
    REQUIRE(simulator.companion_connected());
    const int before = simulator.companion_frames(events::Endpoint::Config);

    simulator.world().set_battery_mv(3600);
    run(simulator, 4200, 9000);
    const int pushed = simulator.companion_frames(events::Endpoint::Config);
    CHECK(pushed > before);

    simulator.world().disconnect_companion();
    run(simulator, 9000, 9200);
    REQUIRE_FALSE(simulator.companion_connected());
    simulator.world().set_external_power(true);
    simulator.world().set_battery_mv(4100);
    run(simulator, 9200, 15000);
    CHECK(simulator.companion_frames(events::Endpoint::Config) == pushed);
}

TEST_CASE("simulator: an ALP-TAS-equipped aircraft enters traffic as ALP-TAS") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);
    REQUIRE(simulator.product().state().own.fix_valid);

    simulator.world().add_aircraft(2000, 0, 0, 30, 270, -1, -1, protocol::System::Alptas);
    run(simulator, 2000, 5000);

    const traffic::TrafficTable& table = simulator.product().state().traffic;
    REQUIRE(table.count() >= 1);
    int alptas = 0;
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* target = table.at(i);
        if (target != nullptr && target->used &&
            target->observation.source == model::Source::Alptas)
            alptas++;
    }
    CHECK(alptas == 1);
}

TEST_CASE("simulator: holding the button switches the device off, a tap never does") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    run(simulator, 0, 2000);

    uint32_t now_ms = press(simulator, 2000);
    run(simulator, now_ms, now_ms + power::kLongPressHoldMs);
    CHECK(simulator.product().shutdown().phase() == power::ShutdownPhase::Running);

    now_ms += power::kLongPressHoldMs;
    simulator.world().hold_button(true);
    run(simulator, now_ms, now_ms + power::kLongPressHoldMs + 100);
    now_ms += power::kLongPressHoldMs + 100;
    CHECK(simulator.product().shutdown().reason() == power::ShutdownReason::LongPress);

    simulator.world().hold_button(false);
    run(simulator, now_ms, now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 100);
    CHECK(simulator.product().ready_to_power_off());
    CHECK_FALSE(simulator.panel_powered());
}

TEST_CASE("simulator: satellites in view are asked for by the page that draws them") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(false);
    run(simulator, 0, 6000);

    CHECK_FALSE(simulator.world().gnss().gsv_enabled());
    CHECK_FALSE(simulator.product().state().gnss.levels_live);
    CHECK(simulator.product().state().gnss.sky.count() == 0);

    uint32_t now_ms = show_satellites(simulator, 6000);
    run(simulator, now_ms, now_ms + 3000);
    REQUIRE(simulator.product().screen().page() == go::Page::Satellites);
    CHECK(simulator.world().gnss().gsv_enabled());
    CHECK(simulator.product().state().gnss.levels_live);
    CHECK(simulator.product().state().gnss.sky.count() > 0);
    CHECK(simulator.product().state().gnss.sky.in_use() == 0);
    CHECK(simulator.product().state().gnss.stage != gnss::Stage::Fixed);

    now_ms = tap(simulator, now_ms + 3000);
    run(simulator, now_ms, now_ms + 3000);
    REQUIRE(simulator.product().screen().page() != go::Page::Satellites);
    CHECK_FALSE(simulator.world().gnss().gsv_enabled());
    CHECK_FALSE(simulator.product().state().gnss.levels_live);
    CHECK(simulator.product().state().gnss.sky.count() == 0);

    now_ms = show_satellites(simulator, now_ms + 3000);
    simulator.world().set_fix(true);
    run(simulator, now_ms, now_ms + 20000);
    REQUIRE(simulator.product().state().own.fix_valid);
    REQUIRE(simulator.product().state().own.tx_settled);

    CHECK(simulator.world().gnss().gsv_enabled());
    CHECK(simulator.product().state().gnss.levels_live);
    CHECK(simulator.product().state().gnss.sky.in_use() > 0);
    CHECK(simulator.product().state().gnss.sky.in_use_of(gnss::System::Gps) > 0);
    CHECK(simulator.product().state().gnss.sky.in_use_of(gnss::System::Beidou) > 0);
}

TEST_CASE("simulator: a confirmed recovery asks for the press, as the board does") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(0);
    run(simulator, 0, 20000);
    simulator.world().connect_companion();
    run(simulator, 20000, 20200);
    simulator.world().send_config("{\"command\":\"recovery\"}");
    run(simulator, 20200, 20400);
    REQUIRE(simulator.product().config_link().config().pending() == common::Pending::Recovery);

    simulator.product().config_link().config().confirm();
    run(simulator, 20400, 20400 + power::kParkSettleMs + power::kReleaseSettleMs + 5000);

    go::Glass expected;
    go::draw_recovery(expected, ports::RecoveryPath::PowerOffToFinish);
    CHECK(glass_is(simulator.panel(), expected));
    CHECK(simulator.product().ready_to_power_off());
}

namespace {

uint32_t running_alive(simulator::Simulator& simulator) {
    uint32_t now_ms = 0;
    for (; now_ms <= 5000; now_ms += simulator::Simulator::kStepMs) simulator.step(now_ms);
    return now_ms;
}

bool step_until_lamp(simulator::Simulator& simulator, uint32_t& now_ms, bool lit) {
    const indication::Indication& wink = indication::indication_for(indication::Condition::Alive);
    const uint32_t end_ms = now_ms + wink.on_ms + wink.off_ms;
    while (now_ms <= end_ms) {
        simulator.step(now_ms);
        now_ms += simulator::Simulator::kStepMs;
        if (simulator.platform().indicator().lit() == lit) return true;
    }
    return false;
}

}

TEST_CASE("simulator: a wink that starts and ends between two looks is still seen once") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    uint32_t now_ms = running_alive(simulator);
    REQUIRE(simulator.product().alarm().indicator_condition() == indication::Condition::Alive);
    (void)simulator.lamp_since_last_look();

    REQUIRE(step_until_lamp(simulator, now_ms, true));
    REQUIRE(step_until_lamp(simulator, now_ms, false));
    CHECK(simulator.lamp_since_last_look() == indication::Colour::Green);
    CHECK(simulator.lamp_since_last_look() == indication::Colour::None);
}

TEST_CASE("simulator: a lamp still lit is seen at every look") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    uint32_t now_ms = running_alive(simulator);
    REQUIRE(simulator.product().alarm().indicator_condition() == indication::Condition::Alive);

    REQUIRE(step_until_lamp(simulator, now_ms, true));
    CHECK(simulator.lamp_since_last_look() == indication::Colour::Green);
    CHECK(simulator.lamp_since_last_look() == indication::Colour::Green);
}

TEST_CASE("simulator: a quiet flight lets the loop sleep between dwells and redraws") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_satellites(11);
    simulator.world().set_altitude_m(1500);
    simulator.world().set_speed_kt(50);
    simulator.world().gnss().latitude_1e7 = 485000000;
    simulator.world().gnss().longitude_1e7 = 85000000;
    run(simulator, 0, 30000);

    int resting = 0;
    int steps = 0;
    uint32_t longest_ms = 0;
    for (uint32_t now_ms = 30005; now_ms <= 40000; now_ms += simulator::Simulator::kStepMs) {
        simulator.step(now_ms);
        const uint32_t due_ms = simulator.product().due_in_ms(now_ms);
        const uint32_t radio_ms = simulator.product().radio().due_in_ms(now_ms);
        CHECK(radio_ms <= 1000);
        CHECK(simulator.product().screen().due_in_ms(now_ms) <= 1000);
        longest_ms = std::max(longest_ms, due_ms);
        if (due_ms > runtime::kServicePassCeilingMs) resting++;
        steps++;
    }
    CHECK(resting * 2 > steps);
    CHECK(longest_ms > 100);
}
