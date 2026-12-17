#include "test/support/screen_rig.h"

TEST_CASE("screen drive: the drive the pilot set reaches the panel on the next refresh") {
    ScreenRig rig;
    rig.settings.panel_drive = ports::PanelDrive::Held;
    rig.run_seconds(3);
    rig.churn_at(2000, 3);
    CHECK(rig.chip.rails_on);

    rig.settings.panel_drive = ports::PanelDrive::Standard;
    rig.churn_at(2000, 3);
    CHECK_FALSE(rig.chip.rails_on);
}

TEST_CASE(
    "screen drive: the powered screen rests its rails once 5 s pass with no refresh, and a screen "
    "changing every second keeps them up") {
    ScreenRig rig;
    rig.settings.panel_drive = ports::PanelDrive::Held;
    rig.run_seconds(3);
    rig.churn(15);
    CHECK(rig.chip.rails_on);

    rig.run_seconds(4);
    CHECK(rig.chip.rails_on);
    rig.run_seconds(2);
    CHECK_FALSE(rig.chip.rails_on);
    CHECK(rig.chip.deep_sleeps == 0);

    rig.churn(1);
    CHECK(rig.chip.rails_on);
}

TEST_CASE(
    "screen drive: switching from the powered screen to standard rests the rails even with no "
    "redraw") {
    ScreenRig rig;
    rig.settings.panel_drive = ports::PanelDrive::Held;
    rig.run_seconds(3);
    rig.churn(3);
    REQUIRE(rig.chip.rails_on);

    rig.settings.panel_drive = ports::PanelDrive::Standard;
    rig.run_seconds(2);
    CHECK_FALSE(rig.chip.rails_on);
    CHECK(rig.chip.deep_sleeps == 0);
}
