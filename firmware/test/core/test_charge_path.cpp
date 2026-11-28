// A switched-off unit on the cable: red while it charges, then SYSTEM OFF, unless a press wakes it.
#include "core/power/charge_path.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

namespace {

ChargeLines cable(bool charging) { return ChargeLines{true, false, charging, false}; }

}  // namespace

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

// TLC's ShortSettle: a cable wake read full before the charger raised its line, and went dark.
TEST_CASE("charge: a cell the charger has not started on yet is not read as full") {
    ChargePath path;
    CHECK(path.step(0, cable(false)) == ChargeVerdict::Stay);
    CHECK(path.step(kChargerSettleMs - 1, cable(false)) == ChargeVerdict::Stay);
    CHECK(path.step(kChargerSettleMs, cable(false)) == ChargeVerdict::Off);
}

// TLC's NoResettle: a cable pulled and put back inside the path read full on its return.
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

// A press that ran the device while still down would count towards the 2 s hold that switches off.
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

// Greptile on #624: a cable in during a recovery's park restarted into the charge path, and the
// restart overwrote the UF2 magic, so the recovery the pilot asked for was lost.
TEST_CASE("charge: a cable in during the walk restarts into the path, but never a recovery") {
    CHECK(restarts_into_charge(true, false, true));
    CHECK_FALSE(restarts_into_charge(true, true, true));
    CHECK_FALSE(restarts_into_charge(true, false, false));
    CHECK_FALSE(restarts_into_charge(false, false, true));
}
