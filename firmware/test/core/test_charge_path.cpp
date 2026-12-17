#include "core/power/charge_path.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

namespace {

ChargeLines cable(bool charging) { return ChargeLines{true, false, charging, false}; }

}

TEST_CASE("charge: the lamp is red while the charger says it charges" *
          doctest::test_suite("main")) {
    ChargePath path;
    CHECK(path.step(0, cable(true)) == ChargeVerdict::Stay);
    CHECK(path.lit());
    CHECK(path.step(60000, cable(true)) == ChargeVerdict::Stay);
    CHECK(path.lit());
}

TEST_CASE("charge: the end of the charge darkens the lamp and switches the unit off" *
          doctest::test_suite("main")) {
    ChargePath path;
    REQUIRE(path.step(0, cable(true)) == ChargeVerdict::Stay);
    CHECK(path.step(1000, cable(false)) == ChargeVerdict::Stay);
    CHECK_FALSE(path.lit());
    CHECK(path.step(1000 + kChargerSettleMs, cable(false)) == ChargeVerdict::Off);
}

TEST_CASE("charge: a cell the charger has not started on yet is not read as full") {
    ChargePath path;
    CHECK(path.step(0, cable(false)) == ChargeVerdict::Stay);
    CHECK(path.step(kChargerSettleMs - 1, cable(false)) == ChargeVerdict::Stay);
    CHECK(path.step(kChargerSettleMs, cable(false)) == ChargeVerdict::Off);
}

TEST_CASE("charge: a cable put back starts the wait for the charger again") {
    ChargePath path;
    REQUIRE(path.step(0, cable(false)) == ChargeVerdict::Stay);
    CHECK(path.step(kChargerSettleMs - 10, ChargeLines{true, true, false, false}) ==
          ChargeVerdict::Stay);
    CHECK(path.step(kChargerSettleMs + 10, cable(false)) == ChargeVerdict::Stay);
    CHECK(path.step(2 * kChargerSettleMs - 10, cable(false)) == ChargeVerdict::Off);
}

TEST_CASE("charge: a cable pulled switches the unit off at once, lamp dark" *
          doctest::test_suite("main")) {
    ChargePath path;
    REQUIRE(path.step(0, cable(true)) == ChargeVerdict::Stay);
    CHECK(path.step(50, ChargeLines{}) == ChargeVerdict::Off);
    CHECK_FALSE(path.lit());
}

TEST_CASE("charge: a press brings the device up once it is released" *
          doctest::test_suite("main")) {
    ChargePath path;
    REQUIRE(path.step(0, cable(true)) == ChargeVerdict::Stay);
    CHECK(path.step(50, ChargeLines{true, false, true, true}) == ChargeVerdict::Stay);
    CHECK_FALSE(path.lit());
    CHECK(path.step(100, cable(true)) == ChargeVerdict::Stay);
    CHECK(path.step(100 + kReleaseSettleMs, cable(true)) == ChargeVerdict::Run);
}

TEST_CASE("charge: a press still brings the device up once the cable is gone") {
    ChargePath path;
    REQUIRE(path.step(0, cable(true)) == ChargeVerdict::Stay);
    REQUIRE(path.step(50, ChargeLines{true, false, true, true}) == ChargeVerdict::Stay);
    CHECK(path.step(100, ChargeLines{}) == ChargeVerdict::Stay);
    CHECK(path.step(100 + kReleaseSettleMs, ChargeLines{}) == ChargeVerdict::Run);
}

TEST_CASE("charge: a cable in during the walk restarts into the path, but never a recovery") {
    CHECK(restart_on_system_off(true, false, Switch::Button, true, true) == Underway::Charging);
    CHECK_FALSE(restart_on_system_off(true, true, Switch::Button, true, true));
    CHECK_FALSE(restart_on_system_off(true, false, Switch::Button, true, false));
    CHECK_FALSE(restart_on_system_off(false, false, Switch::Button, true, true));
}

TEST_CASE(
    "charge: in cable mode a cable in during the walk restarts into a run, and a stale edge with "
    "no cable restarts nothing") {
    CHECK(restart_on_system_off(true, false, Switch::Cable, true, true) == Underway::Running);
    CHECK(restart_on_system_off(false, false, Switch::Cable, true, true) == Underway::Running);
    CHECK_FALSE(restart_on_system_off(true, true, Switch::Cable, true, true));
    CHECK_FALSE(restart_on_system_off(false, true, Switch::Cable, true, true));
    CHECK_FALSE(restart_on_system_off(true, false, Switch::Cable, false, true));
    CHECK_FALSE(restart_on_system_off(false, false, Switch::Cable, false, true));
    CHECK_FALSE(restart_on_system_off(true, false, Switch::Button, false, true));
    CHECK_FALSE(restart_on_system_off(true, false, Switch::Cable, true, false));
    CHECK_FALSE(restart_on_system_off(false, false, Switch::Cable, true, false));
}
