#include "core/timing/channel.h"
#include "core/timing/slot.h"
#include "core/uplink/band_o.h"
#include "doctest/doctest.h"
#include "protocols/adsl/physical.h"
#include "protocols/adsl/uplink.h"

using namespace skyblip;
using namespace skyblip::uplink;

namespace {

timing::ClockState locked_clock() {
    timing::ClockState clock;
    clock.utc_valid = true;
    clock.pps_locked = true;
    return clock;
}

}

TEST_CASE("band O: the power into the cable keeps 500 mW ERP at the antenna" *
          doctest::test_suite("main")) {
    CHECK(int(conducted_power_dbm(0, 0, 28)) == 27);
    CHECK(int(conducted_power_dbm(385, 0, 28)) == 23);
    CHECK(int(conducted_power_dbm(385, 150, 28)) == 24);
    CHECK(int(conducted_power_dbm(-215, 0, 28)) == 28);
    for (int32_t gain = -1000; gain <= 3500; gain += 7) {
        for (int32_t loss = 0; loss <= 900; loss += 13) {
            const int32_t erp_centi_dbm = conducted_power_dbm(gain, loss, 28) * 100 + gain - loss;
            REQUIRE(erp_centi_dbm <= 2700);
        }
    }
}

TEST_CASE("band O: a radio is never asked for more than it can give") {
    CHECK(int(conducted_power_dbm(0, 0, 22)) == 22);
    CHECK(int(conducted_power_dbm(-1000, 2000, 22)) == 22);
    CHECK(int(conducted_power_dbm(600, 0, 22)) == 21);
    CHECK(int(conducted_power_dbm(-1000, 2000, 28)) == 28);
}

TEST_CASE("band O: a part of a decibel is given up, not taken, on either side of 0 dBm") {
    CHECK(int(conducted_power_dbm(1, 0, 28)) == 26);
    CHECK(int(conducted_power_dbm(2701, 0, 28)) == -1);
    CHECK(int(conducted_power_dbm(2800, 0, 28)) == -1);
    CHECK(int(conducted_power_dbm(INT32_MAX, INT32_MIN, 28)) == INT8_MIN);
    CHECK(int(conducted_power_dbm(INT32_MIN, INT32_MAX, 28)) == 28);
}

TEST_CASE("band O: a station spends 10% of the hour where a Go spends 1%" *
          doctest::test_suite("main")) {
    timing::AirTime station(kBandODutyCyclePermille);
    CHECK(station.limit_permille() == 100);
    CHECK(station.budget_ms() == 360000);
    station.spend(0, 359990);
    CHECK(station.may_spend(1000, 10));
    CHECK_FALSE(station.may_spend(1000, 11));

    timing::AirTime go;
    CHECK(go.limit_permille() == timing::AirTime::kLimitPermille);
    CHECK(go.budget_ms() == timing::AirTime::kBudgetMs);
    go.spend(0, timing::AirTime::kBudgetMs);
    CHECK_FALSE(go.may_spend(1000, 1));
}

TEST_CASE("band O: a ground station keys inside the uplink window and nowhere else" *
          doctest::test_suite("main")) {
    const timing::ClockState clock = locked_clock();
    for (int phase_ms = 0; phase_ms < 1000; phase_ms++) {
        CAPTURE(phase_ms);
        const timing::SlotPlan plan = timing::Scheduler::ground_plan(phase_ms, clock);
        const bool inside = phase_ms >= 207 && phase_ms < 442;
        REQUIRE(plan.state == timing::SlotState::UplinkRxOBand);
        REQUIRE(plan.band == timing::Band::O);
        REQUIRE(plan.tx_allowed == inside);
        REQUIRE(plan.listen_only == !inside);
        REQUIRE(plan.frequency_hz == (inside ? adsl::kOBandHz : 0));
    }
}

TEST_CASE("band O: the ground plan names the span it may emit in, then the span it sleeps") {
    const timing::ClockState clock = locked_clock();
    const timing::SlotPlan emit = timing::Scheduler::ground_plan(300, clock);
    CHECK(emit.start_ms == 210);
    CHECK(emit.end_ms == 435);
    const timing::SlotPlan sleep = timing::Scheduler::ground_plan(700, clock);
    CHECK(sleep.start_ms == 442);
    CHECK(sleep.end_ms == 1207);
    CHECK(timing::Scheduler::ground_plan(-5, clock).frequency_hz == 0);
    CHECK(timing::Scheduler::ground_plan(1300, clock).tx_allowed);
}

TEST_CASE("band O: a ground station without UTC or without its PPS stays silent") {
    timing::ClockState clock = locked_clock();
    clock.pps_locked = false;
    clock.pps_edge_us = 1;
    CHECK_FALSE(timing::Scheduler::ground_plan(300, clock).tx_allowed);
    CHECK(timing::Scheduler::ground_plan(300, clock).listen_only);
    clock = locked_clock();
    clock.utc_valid = false;
    CHECK_FALSE(timing::Scheduler::ground_plan(300, clock).tx_allowed);
    CHECK(timing::Scheduler::ground_plan(300, clock).listen_only);
}
