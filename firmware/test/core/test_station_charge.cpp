#include "core/power/station_charge.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

namespace {

events::BarometerSample box_at(int16_t temperature_dc, uint32_t at_ms) {
    return {101325000, at_ms, temperature_dc, true};
}

StationChargeDecision decided_at(int16_t temperature_dc) {
    StationChargeGate gate;
    gate.apply(box_at(temperature_dc, 1000));
    return gate.decide(true, 1000);
}

}

TEST_CASE("station charge: the cell charges with the box between 5 and 45 C" *
          doctest::test_suite("main")) {
    CHECK(decided_at(200).allow_charge);
    CHECK(decided_at(200).condition == ChargeCondition::Ok);

    CHECK(decided_at(50).allow_charge);
    CHECK_FALSE(decided_at(49).allow_charge);
    CHECK(decided_at(49).condition == ChargeCondition::TooCold);
    CHECK(decided_at(-150).condition == ChargeCondition::TooCold);

    CHECK(decided_at(450).allow_charge);
    CHECK_FALSE(decided_at(451).allow_charge);
    CHECK(decided_at(451).condition == ChargeCondition::TooHot);
    CHECK(decided_at(700).condition == ChargeCondition::TooHot);
}

TEST_CASE("station charge: no box temperature, no charge" * doctest::test_suite("main")) {
    StationChargeGate gate;
    CHECK_FALSE(gate.decide(true, 0).allow_charge);
    CHECK(gate.decide(true, 0).condition == ChargeCondition::Unknown);
}

TEST_CASE("station charge: a box temperature older than 30 s stops the charge" *
          doctest::test_suite("main")) {
    StationChargeGate gate;
    gate.apply(box_at(200, 1000));

    CHECK(gate.decide(true, 31000).allow_charge);
    CHECK_FALSE(gate.decide(true, 31001).allow_charge);
    CHECK(gate.decide(true, 31001).condition == ChargeCondition::Unknown);

    gate.apply(box_at(200, 40000));
    CHECK(gate.decide(true, 40000).allow_charge);
}

TEST_CASE("station charge: a sensor that stops reading its temperature stops the charge at once") {
    StationChargeGate gate;
    gate.apply(box_at(200, 1000));
    gate.apply({101325000, 2000, 200, false});

    CHECK_FALSE(gate.decide(true, 2000).allow_charge);
}

TEST_CASE("station charge: the clock wrapping neither ages a reading nor revives a dead one") {
    constexpr uint32_t kBeforeWrapMs = 0xFFFFFFFFu - 999;

    StationChargeGate fresh;
    fresh.apply(box_at(200, kBeforeWrapMs));
    CHECK(fresh.decide(true, 5000).allow_charge);

    StationChargeGate dead;
    dead.apply(box_at(200, 1000));
    CHECK_FALSE(dead.decide(true, 60000).allow_charge);
    CHECK_FALSE(dead.decide(true, 1000).allow_charge);
}

TEST_CASE("station charge: with no external power there is nothing to allow") {
    StationChargeGate gate;
    gate.apply(box_at(200, 1000));

    CHECK_FALSE(gate.decide(false, 1000).allow_charge);
    CHECK(gate.decide(false, 1000).condition == ChargeCondition::Unknown);
    CHECK(gate.decide(true, 1000).allow_charge);
}

TEST_CASE("station charge: an update waits for external power or half a cell" *
          doctest::test_suite("main")) {
    CHECK(StationChargeGate::may_ota(true, true, 10));
    CHECK(StationChargeGate::may_ota(true, false, 0));

    CHECK(StationChargeGate::may_ota(false, true, 50));
    CHECK_FALSE(StationChargeGate::may_ota(false, true, 49));
    CHECK_FALSE(StationChargeGate::may_ota(false, false, 90));
}

TEST_CASE("station charge: the hours left are the charge left over the draw") {
    CHECK(StationChargeGate::hours_left(100, 3000, 100) == 30);
    CHECK(StationChargeGate::hours_left(50, 3000, 100) == 15);
    CHECK(StationChargeGate::hours_left(50, 3500, 120) == 14);
    CHECK(StationChargeGate::hours_left(0, 3000, 100) == 0);
    CHECK(StationChargeGate::hours_left(255, 3000, 100) == 30);
    CHECK(StationChargeGate::hours_left(100, 65535, 1) == 65535);
    CHECK_FALSE(StationChargeGate::hours_left(80, 3000, 0).has_value());
}

TEST_CASE("station charge: the station warns, parks and goes flat above the hardware cutoff") {
    CutoffMonitor monitor{kStationLadder};
    const auto held_at = [&monitor](uint16_t mv) {
        for (int i = 0; i < kLevelSamples; i++) monitor.apply({mv, false});
        return monitor.level();
    };

    CHECK(held_at(3600) == PowerLevel::Normal);
    CHECK(held_at(3599) == PowerLevel::Low);
    CHECK(held_at(3449) == PowerLevel::Critical);
    CHECK(held_at(3199) == PowerLevel::Flat);
    CHECK(monitor.cutoff());
    CHECK(kHardwarePowerOffMv < 3199);
}
