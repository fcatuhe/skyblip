#include "test/support/screen_rig.h"

TEST_CASE("screen drive: the full drive washes every twelfth refresh, and counts it as a full") {
    ScreenRig rig;
    rig.settings.panel_drive = ports::PanelDrive::Full;
    rig.run_seconds(3);
    const uint32_t fulls = rig.state.duty.panel_full_refreshes;
    const uint32_t partials = rig.state.duty.panel_partial_refreshes;

    rig.churn_at(3000, 2 * go::ScreenService::kRefreshesPerFullDrive);

    CHECK(rig.state.duty.panel_full_refreshes - fulls == 2);
    CHECK(rig.state.duty.panel_partial_refreshes - partials ==
          uint32_t(2 * go::ScreenService::kRefreshesPerFullDrive - 2));
}

TEST_CASE("screen drive: the standard drive costs no full in the same run") {
    ScreenRig rig;
    rig.run_seconds(3);
    const uint32_t fulls = rig.state.duty.panel_full_refreshes;

    rig.churn_at(3000, 2 * go::ScreenService::kRefreshesPerFullDrive);

    CHECK(rig.state.duty.panel_full_refreshes == fulls);
}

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
