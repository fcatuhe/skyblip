#include <vector>

#include "core/indication/lamp.h"
#include "core/indication/sign.h"
#include "core/power/cutoff.h"
#include "core/power/shutdown.h"
#include "doctest/doctest.h"
#include "simulator/simulator.h"
#include "test/support/bravo_rig.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

platform::host::Indicator& lamp_of(Rig& rig) { return rig.platform.indicator(); }

void settle(Rig& rig, uint32_t for_ms = 5000) { rig.run_for(for_ms); }

uint32_t step_until_lit(Rig& rig, uint32_t within_ms) {
    for (uint32_t end = rig.now_ms + within_ms; rig.now_ms <= end; rig.now_ms += 10) {
        rig.platform.clock().set_milliseconds(rig.now_ms);
        rig.product.run_pass(rig.now_ms);
        if (lamp_of(rig).lit()) return rig.now_ms;
    }
    return 0;
}

}

TEST_CASE("product: a running device with no fix winks blue, and green once it has one" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    settle(rig);

    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::NoFix);
    REQUIRE(step_until_lit(rig, 3500) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Blue);

    rig.push_fix(500, 1);
    settle(rig, 500);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Alive);
    REQUIRE(step_until_lit(rig, 3500) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Green);
}

TEST_CASE("product: a healthy device holds its lamp dark almost all the time") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(500, 1);

    uint32_t lit_passes = 0;
    uint32_t passes = 0;
    for (uint32_t now_ms = 0; now_ms <= 60000; now_ms += 10) {
        rig.platform.clock().set_milliseconds(now_ms);
        rig.product.run_pass(now_ms);
        passes++;
        if (lamp_of(rig).lit()) lit_passes++;
    }
    REQUIRE(passes > 0);
    const uint32_t duty_permille = 1000u * lit_passes / passes;
    MESSAGE("alive duty measured through the product: ", duty_permille, "/1000");
    CHECK(duty_permille <= indication::kSteadyDutyCeilingPermille);
    CHECK(lamp_of(rig).lightings() >= 15);
}

TEST_CASE("product: with a PPS lock the wink falls on the UTC grid, not on when the fix came") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.utc_offset_s = 1;
    std::vector<uint32_t> green_from_ms;
    bool was_lit = false;
    for (uint32_t now_ms = 0; now_ms <= 15000; now_ms += 10) {
        if (now_ms % 1000 == 0) {
            rig.push_timed_fix(0, 500);
            rig.utc_offset_s++;
        }
        rig.platform.clock().set_milliseconds(now_ms);
        rig.product.run_pass(now_ms);
        const bool lit = lamp_of(rig).lit();
        if (lit && !was_lit && lamp_of(rig).lamp() == indication::Colour::Green)
            green_from_ms.push_back(now_ms);
        was_lit = lit;
    }
    REQUIRE(rig.state().clock.utc_s != 0);
    REQUIRE(green_from_ms.size() >= 4);
    MESSAGE("the fix's own wink at ", green_from_ms.front(), " ms");
    for (size_t i = 1; i < green_from_ms.size(); i++) CHECK(green_from_ms[i] % 3000 == 2000);
}

TEST_CASE("product: Go and Bravo with NMEA UTC and no fix wink blue together without PPS") {
    Rig go;
    BravoRig bravo;
    REQUIRE(go.setup() == Status::Ok);
    REQUIRE(bravo.setup() == Status::Ok);
    go.platform.pps().set_locked(false);
    bravo.platform.pps().set_locked(false);

    constexpr uint32_t kBravoBootLagMs = 1370;
    constexpr uint32_t kGoLatencyMs = parts::L76k::kBurstStartMs + parts::L76k::kBurstMs;
    constexpr uint32_t kBravoLatencyMs = parts::Ag3335::kBurstStartMs + parts::Ag3335::kBurstMs;
    uint32_t go_sentences = 0;
    uint32_t bravo_sentences = 0;
    uint32_t last_go_second = 0;
    uint32_t last_bravo_second = 0;

    std::vector<uint32_t> go_winks;
    std::vector<uint32_t> bravo_winks;
    bool go_was_lit = false;
    bool bravo_was_lit = false;

    for (uint32_t world_ms = 0; world_ms <= 16000; world_ms += 10) {
        const uint32_t utc_second = world_ms / 1000;
        if (utc_second >= 1 && world_ms % 1000 >= kGoLatencyMs && utc_second != last_go_second) {
            last_go_second = utc_second;
            const uint32_t arrived_ms = utc_second * 1000 + kGoLatencyMs;
            gnss::GnssSolution dated{};
            dated.utc_valid = true;
            dated.utc_s = kBaseUtcS + utc_second;
            dated.pps_latency_ms = kGoLatencyMs;
            dated.sentences = ++go_sentences;
            go.product.bus().gnss.push(dated);
            go.platform.clock().set_milliseconds(arrived_ms);
            go.product.run_pass(arrived_ms);
        }
        go.platform.clock().set_milliseconds(world_ms);
        go.product.run_pass(world_ms);
        const bool go_lit = lamp_of(go).lit() && lamp_of(go).lamp() == indication::Colour::Blue;
        if (go_lit && !go_was_lit && world_ms >= 5000) go_winks.push_back(world_ms);
        go_was_lit = go_lit;

        if (world_ms < kBravoBootLagMs) continue;
        const uint32_t bravo_ms = world_ms - kBravoBootLagMs;
        if (utc_second >= 2 && world_ms % 1000 >= kBravoLatencyMs &&
            utc_second != last_bravo_second) {
            last_bravo_second = utc_second;
            const uint32_t arrived_ms = utc_second * 1000 + kBravoLatencyMs - kBravoBootLagMs;
            gnss::GnssSolution dated{};
            dated.utc_valid = true;
            dated.utc_s = kBaseUtcS + utc_second;
            dated.pps_latency_ms = kBravoLatencyMs;
            dated.sentences = ++bravo_sentences;
            bravo.product.bus().gnss.push(dated);
            bravo.platform.clock().set_milliseconds(arrived_ms);
            bravo.product.run_pass(arrived_ms);
        }
        bravo.platform.clock().set_milliseconds(bravo_ms);
        bravo.product.run_pass(bravo_ms);
        const bool bravo_lit = bravo.platform.indicator().lit() &&
                               bravo.platform.indicator().lamp() == indication::Colour::Blue;
        if (bravo_lit && !bravo_was_lit && world_ms >= 5000) bravo_winks.push_back(world_ms);
        bravo_was_lit = bravo_lit;
    }

    REQUIRE_FALSE(go.state().clock.pps_locked);
    REQUIRE_FALSE(bravo.state().clock.pps_locked);
    REQUIRE(go_winks.size() >= 3);
    CHECK(go_winks == bravo_winks);
    for (const uint32_t wink_ms : go_winks) CHECK(wink_ms % 3000 == 0);
}

TEST_CASE("product: Go and Bravo stay synced in blue after losing fix and PPS at different times") {
    Rig go;
    BravoRig bravo;
    REQUIRE(go.setup() == Status::Ok);
    REQUIRE(bravo.setup() == Status::Ok);

    constexpr uint32_t kBravoBootLagMs = 1000;
    constexpr uint32_t kGoLostFixMs = 5200;
    constexpr uint32_t kBravoLostFixMs = 6400;
    uint32_t go_sentences = 0;
    uint32_t bravo_sentences = 0;
    uint32_t last_go_second = 0;
    uint32_t last_bravo_second = 0;

    std::vector<uint32_t> go_winks;
    std::vector<uint32_t> bravo_winks;
    bool go_was_lit = false;
    bool bravo_was_lit = false;

    for (uint32_t world_ms = 0; world_ms <= 20000; world_ms += 10) {
        const uint32_t utc_second = world_ms / 1000;
        const bool go_has_fix = world_ms < kGoLostFixMs;
        go.platform.clock().set_milliseconds(world_ms);
        if (utc_second >= 1 && world_ms % 1000 == 100 && utc_second != last_go_second) {
            last_go_second = utc_second;
            if (go_has_fix) {
                go.platform.pps().set_locked(true);
                go.product.bus().gnss.push(
                    timed_fix({.utc_offset_s = utc_second, .sentences = ++go_sentences}));
            } else {
                go.platform.pps().set_locked(false);
                gnss::GnssSolution dated{};
                dated.utc_valid = true;
                dated.utc_s = kBaseUtcS + utc_second;
                dated.sentences = ++go_sentences;
                go.product.bus().gnss.push(dated);
            }
        }
        go.product.run_pass(world_ms);
        const bool go_lit = lamp_of(go).lit() && lamp_of(go).lamp() == indication::Colour::Blue;
        if (go_lit && !go_was_lit && world_ms >= 10000) go_winks.push_back(world_ms);
        go_was_lit = go_lit;

        if (world_ms < kBravoBootLagMs) continue;
        const uint32_t bravo_ms = world_ms - kBravoBootLagMs;
        const bool bravo_has_fix = world_ms < kBravoLostFixMs;
        bravo.platform.clock().set_milliseconds(bravo_ms);
        if (utc_second >= 2 && world_ms % 1000 == 140 && utc_second != last_bravo_second) {
            last_bravo_second = utc_second;
            if (bravo_has_fix) {
                bravo.platform.pps().set_locked(true);
                bravo.product.bus().gnss.push(
                    timed_fix({.utc_offset_s = utc_second, .sentences = ++bravo_sentences}));
            } else {
                bravo.platform.pps().set_locked(false);
                gnss::GnssSolution dated{};
                dated.utc_valid = true;
                dated.utc_s = kBaseUtcS + utc_second;
                dated.sentences = ++bravo_sentences;
                bravo.product.bus().gnss.push(dated);
            }
        }
        bravo.product.run_pass(bravo_ms);
        const bool bravo_lit = bravo.platform.indicator().lit() &&
                               bravo.platform.indicator().lamp() == indication::Colour::Blue;
        if (bravo_lit && !bravo_was_lit && world_ms >= 10000) bravo_winks.push_back(world_ms);
        bravo_was_lit = bravo_lit;
    }

    REQUIRE_FALSE(go.state().clock.pps_locked);
    REQUIRE_FALSE(bravo.state().clock.pps_locked);
    REQUIRE(go.product.alarm().indicator_condition() == indication::Condition::NoFix);
    REQUIRE(bravo.product.alarm().indicator_condition() == indication::Condition::NoFix);
    REQUIRE(go_winks.size() >= 3);
    CHECK(go_winks == bravo_winks);
    for (const uint32_t wink_ms : go_winks) CHECK(wink_ms % 3000 == 0);
}

TEST_CASE("product: a critical cell blinks the lamp red" * doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(500, 1);
    settle(rig);
    REQUIRE(rig.product.alarm().indicator_condition() == indication::Condition::Alive);

    rig.platform.battery().divider_mv =
        boards::t_echo_plus::kTEchoPlusPack.ladder.critical_mv - 100;
    settle(rig, 5000);
    REQUIRE(rig.state().power.level == power::PowerLevel::Critical);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Critical);
    REQUIRE(step_until_lit(rig, 1000) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Red);
}

TEST_CASE("product: a cell past the knee winks red at the rate a healthy one winks green") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(500, 1);
    settle(rig);
    REQUIRE(rig.product.alarm().indicator_condition() == indication::Condition::Alive);

    rig.platform.battery().divider_mv = boards::t_echo_plus::kTEchoPlusPack.ladder.low_mv - 50;
    settle(rig, 5000);
    REQUIRE(rig.state().power.level == power::PowerLevel::Low);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Low);
    REQUIRE(step_until_lit(rig, 3500) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Red);

    const indication::Indication& low = indication::indication_for(indication::Condition::Low);
    const indication::Indication& alive = indication::indication_for(indication::Condition::Alive);
    CHECK(low.on_ms == alive.on_ms);
    CHECK(low.off_ms == alive.off_ms);

    rig.platform.battery().divider_mv =
        boards::t_echo_plus::kTEchoPlusPack.ladder.critical_mv - 100;
    settle(rig, 5000);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Critical);
}

TEST_CASE("product: a divider that reads nothing does not blink like a flat cell") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(500, 1);
    rig.platform.battery().divider_mv = 200;
    settle(rig, 8000);

    CHECK(rig.state().power.level == power::PowerLevel::Unknown);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Alive);
}

TEST_CASE("product: a cable in leaves the lamp saying what the charger cannot") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(500, 1);
    settle(rig);

    rig.platform.battery().external_power = true;
    rig.platform.battery().divider_mv = 4000;
    settle(rig, 5000);
    REQUIRE(rig.state().power.battery.charging);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Alive);
    REQUIRE(step_until_lit(rig, 3500) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Green);
}

TEST_CASE("product: a low cell on the cable is not low, and the cutoff monitor is why") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv =
        boards::t_echo_plus::kTEchoPlusPack.ladder.critical_mv - 200;
    settle(rig, 6000);
    REQUIRE(rig.state().power.level == power::PowerLevel::Critical);
    REQUIRE(rig.product.alarm().indicator_condition() == indication::Condition::Critical);

    rig.platform.battery().external_power = true;
    settle(rig, 5000);
    CHECK(rig.state().power.level == power::PowerLevel::Normal);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::NoFix);
}

TEST_CASE(
    "product: a device on its way down signs off, then darkens the lamp and lets go of the pins") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    settle(rig);
    REQUIRE(step_until_lit(rig, 3500) > 0);

    rig.product.shutdown().request(power::ShutdownReason::LongPress, rig.now_ms);
    const uint32_t first_pulse_ms = rig.now_ms + indication::kSignOff.lead_ms + 100;
    rig.run(rig.now_ms, first_pulse_ms);
    REQUIRE(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Red);

    const uint32_t signed_off_ms = rig.now_ms + indication::length_ms(indication::kSignOff) + 100;
    rig.run(first_pulse_ms + 50, signed_off_ms);
    CHECK_FALSE(lamp_of(rig).lit());
    CHECK(lamp_of(rig).parked());
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Off);

    const uint32_t lightings = lamp_of(rig).lightings();
    rig.run(signed_off_ms, signed_off_ms + 20000);
    CHECK(lamp_of(rig).lightings() == lightings);
    CHECK_FALSE(lamp_of(rig).lit());
}

TEST_CASE("product: a press from off signs on with one green pulse, felt as it is lit") {
    Rig rig;
    rig.platform.system_power().causes = power::ResetCause::LowPowerWake;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 100, 10);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Green);
    CHECK(rig.platform.annunciator().vibrating());

    rig.run(110, 100 + indication::kSignOnPulseMs, 10);
    CHECK_FALSE(rig.platform.annunciator().vibrating());
    CHECK(rig.platform.annunciator().motor_starts() == 1);
    CHECK(rig.platform.annunciator().silences() == 0);
}

TEST_CASE("product: an alarm on off or visual still signs off in the hand, and sounds nothing") {
    for (const go::Alarm alarm : {go::Alarm::Off, go::Alarm::Visual}) {
        CAPTURE(static_cast<int>(alarm));
        Rig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.settings().alarm = alarm;
        settle(rig);

        rig.product.shutdown().request(power::ShutdownReason::LongPress, rig.now_ms);
        rig.run(rig.now_ms, rig.now_ms + indication::length_ms(indication::kSignOff) + 100, 10);
        CHECK(rig.platform.annunciator().motor_starts() == 3);
        CHECK(rig.platform.annunciator().tone_commands() == 0);
        CHECK(lamp_of(rig).parked());
    }
}

TEST_CASE(
    "product: a restart or a first power-on signs nothing, and an install goes down unsigned") {
    for (const power::ResetCause causes :
         {power::ResetCause::PowerOn, power::ResetCause::Software,
          power::ResetCause::Watchdog | power::ResetCause::LowPowerWake}) {
        Rig rig;
        rig.platform.system_power().causes = causes;
        REQUIRE(rig.setup() == Status::Ok);
        settle(rig, 1000);
        CHECK(rig.platform.annunciator().motor_starts() == 0);

        rig.product.shutdown().request(power::ShutdownReason::Install, rig.now_ms);
        rig.run(rig.now_ms, rig.now_ms + 200, 10);
        CHECK(rig.platform.annunciator().motor_starts() == 0);
        CHECK(lamp_of(rig).parked());
    }
}

TEST_CASE("product: a unit with no status LED flies and lights nothing") {
    constexpr ports::Capabilities kNoLamp = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Indicator));
    Rig rig{kNoLamp};
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(ports::has(rig.product.capabilities(), ports::Capability::Indicator));

    rig.push_fix(500, 1);
    settle(rig, 10000);

    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Alive);
    CHECK(lamp_of(rig).shows() == 0);
    CHECK_FALSE(lamp_of(rig).lit());
}

TEST_CASE("product: switching the alarm off silences the buzzer and does not darken the lamp") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.settings().alarm = go::Alarm::Off;
    rig.push_fix(500, 1);
    settle(rig);

    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::Alive);
    REQUIRE(step_until_lit(rig, 3500) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Green);
    CHECK_FALSE(rig.product.alarm().sounding());
}

TEST_CASE("product: an urgent target takes the lamp off the wink" * doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    platform::host::Indicator& lamp = simulator.platform().indicator();

    constexpr uint32_t kStepMs = simulator::Simulator::kStepMs;
    auto run = [&](uint32_t from, uint32_t to) {
        for (uint32_t now_ms = from; now_ms <= to; now_ms += kStepMs) simulator.step(now_ms);
    };

    run(0, 2000);
    REQUIRE(simulator.product().alarm().indicator_condition() != indication::Condition::Alarm);

    simulator.world().add_threat();
    run(2000, 6000);
    REQUIRE(simulator.product().state().alarm_level >= indication::kAlarmTakesLamp);
    CHECK(simulator.product().alarm().indicator_condition() == indication::Condition::Alarm);

    const uint32_t shows = lamp.shows();
    run(6000, 8000);
    CHECK(lamp.shows() - shows >= 10);
}

TEST_CASE(
    "product: the front light scales status, caution and warning lamp duties, and returns to full "
    "when off") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(500, 1);
    settle(rig);
    REQUIRE(rig.product.alarm().indicator_condition() == indication::Condition::Alive);
    REQUIRE(step_until_lit(rig, 3500) > 0);
    CHECK(lamp_of(rig).lamp() == indication::Colour::Green);
    CHECK(lamp_of(rig).duty_permille() == ports::Indicator::kFullPermille);

    const struct {
        ports::Backlight level;
        uint16_t status_permille;
        uint16_t caution_permille;
        uint16_t warning_permille;
    } steps[] = {
        {ports::Backlight::Low, 2, 10, 50},
        {ports::Backlight::Medium, 6, 30, 150},
        {ports::Backlight::High, 20, 100, 500},
        {ports::Backlight::Off, 1000, 1000, 1000},
    };
    for (const auto& step : steps) {
        rig.product.screen().set_backlight(step.level);
        REQUIRE(step_until_lit(rig, 3500) > 0);
        CHECK(lamp_of(rig).lamp() == indication::Colour::Green);
        CHECK(lamp_of(rig).duty_permille() == step.status_permille);
    }

    rig.platform.battery().divider_mv = boards::t_echo_plus::kTEchoPlusPack.ladder.low_mv - 50;
    settle(rig, 5000);
    REQUIRE(rig.product.alarm().indicator_condition() == indication::Condition::Low);
    for (const auto& step : steps) {
        rig.product.screen().set_backlight(step.level);
        REQUIRE(step_until_lit(rig, 3500) > 0);
        CHECK(lamp_of(rig).lamp() == indication::Colour::Red);
        CHECK(lamp_of(rig).duty_permille() == step.caution_permille);
    }

    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().add_threat();
    uint32_t now_ms = 0;
    for (; now_ms <= 6000; now_ms += simulator::Simulator::kStepMs) simulator.step(now_ms);
    REQUIRE(simulator.product().alarm().indicator_condition() == indication::Condition::Alarm);
    for (const auto& step : steps) {
        simulator.product().screen().set_backlight(step.level);
        bool lit = false;
        for (uint32_t end = now_ms + 400; now_ms <= end && !lit;
             now_ms += simulator::Simulator::kStepMs) {
            simulator.step(now_ms);
            lit = simulator.platform().indicator().lit();
        }
        REQUIRE(lit);
        CHECK(simulator.platform().indicator().lamp() == indication::Colour::Red);
        CHECK(simulator.platform().indicator().duty_permille() == step.warning_permille);
    }

    rig.product.screen().set_backlight(ports::Backlight::Low);
    rig.run_for(50);
    rig.platform.system_power().supply_warning = true;
    rig.run_for(20);
    REQUIRE(rig.state().power.supply_warned);
    rig.product.shutdown().request(power::ShutdownReason::LongPress, rig.now_ms);
    const uint32_t shutdown_start_ms = rig.now_ms;
    int red_pulses = 0;
    bool was_lit = false;
    for (uint32_t t = shutdown_start_ms; t <= shutdown_start_ms + power::kParkSettleMs + 500;
         t += 10) {
        rig.platform.clock().set_milliseconds(t);
        rig.product.run_pass(t);
        const bool lit = lamp_of(rig).lit();
        if (lit && !was_lit) {
            red_pulses++;
            CHECK(lamp_of(rig).lamp() == indication::Colour::Red);
            CHECK(lamp_of(rig).duty_permille() == 10);
        }
        was_lit = lit;
    }
    CHECK(red_pulses == indication::kSignOff.pulses);
    CHECK(lamp_of(rig).parked());
    CHECK_FALSE(lamp_of(rig).lit());
}
