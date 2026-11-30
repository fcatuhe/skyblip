#include "test/support/glass_text.h"
#include "test/support/screen_rig.h"

using skyblip::reads_in;

namespace {

constexpr int kAltitudeLeft = 134, kAltitudeRight = 200;
constexpr int kTopValueTop = 15, kTopValueBottom = 29;

}

TEST_CASE("sixpack readings: the altimeter reads above sea level, not above the ellipsoid" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    rig.state.own.altitude_msl_mm = 1000000;
    rig.state.own.altitude_hae_mm = 1046000;
    rig.run_seconds(3);
    rig.show(go::Page::SixPack);
    rig.run_seconds(2);
    REQUIRE(rig.screen.page() == go::Page::SixPack);

    const go::Glass& canvas = rig.screen.framebuffer();
    CHECK(
        reads_in(canvas, "3281", kAltitudeLeft, kTopValueTop, kAltitudeRight, kTopValueBottom, 2));
    CHECK_FALSE(
        reads_in(canvas, "3432", kAltitudeLeft, kTopValueTop, kAltitudeRight, kTopValueBottom, 2));
}
