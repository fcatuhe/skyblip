#include "core/power/cutoff.h"
#include "doctest/doctest.h"
#include "test/support/skypost_rig.h"

using namespace skyblip;

TEST_CASE(
    "skypost power: an implausible zero reading between two flat sags breaks the cutoff run") {
    TBeamRig rig;
    rig.power.external_power = false;
    rig.bring_up();

    rig.power.battery_mv = power::kFlatMv - 10;
    rig.seconds(2);
    REQUIRE_FALSE(rig.snapshot().power.battery_flat);
    REQUIRE_FALSE(rig.power.powered_off());

    rig.power.battery_mv = 0;
    rig.seconds(1);

    rig.power.battery_mv = power::kFlatMv - 10;
    rig.seconds(1);
    CHECK_FALSE(rig.snapshot().power.battery_flat);
    CHECK_FALSE(rig.power.powered_off());
}

TEST_CASE("skypost power: external power with no cell reports a normal power level") {
    TBeamRig rig;
    rig.power.external_power = true;
    rig.power.battery_mv = 0;
    rig.bring_up();
    rig.seconds(2);
    CHECK(rig.snapshot().power.level == power::PowerLevel::Normal);
}
