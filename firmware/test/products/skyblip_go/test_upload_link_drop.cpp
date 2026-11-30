#include "doctest/doctest.h"
#include "test/support/product_rig.h"
#include "test/support/update_rig.h"

using namespace skyblip;

TEST_CASE("product: an upload that lands as its phone's link drops still installs") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(config(rig).upload_allowed());

    rig.platform.dfu().finished_upload = true;
    rig.drop_link();
    pass(rig);
    CHECK(rig.product.shutdown().going_down());
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Install);

    rig.run_for(power::kParkSettleMs + power::kReleaseSettleMs + 500);
    CHECK(rig.platform.dfu().triggered == 1);
}

TEST_CASE("product: a window whose phone leaves before the upload lands closes") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(config(rig).upload_allowed());

    rig.drop_link();
    pass(rig);
    CHECK_FALSE(config(rig).updating());
    rig.platform.dfu().finished_upload = true;
    rig.run_for(5000);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.platform.dfu().triggered == 0);
}
