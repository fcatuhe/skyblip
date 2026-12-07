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
