#include "core/flight/turn.h"
#include "core/units/units.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::flight;

namespace {

uint16_t cordic9(int degrees) { return to_cordic9(CentiDegrees(degrees * 100)).value; }

}

TEST_CASE("turn: the difference between two tracks is taken the short way round") {
    CHECK(track_delta_c9(cordic9(10), cordic9(350)) > 0);
    CHECK(track_delta_c9(cordic9(350), cordic9(10)) < 0);
    CHECK(track_delta_c9(cordic9(10), cordic9(350)) < 32);
    CHECK(track_delta_c9(cordic9(350), cordic9(10)) > -32);
    CHECK(track_delta_c9(cordic9(0), cordic9(0)) == 0);
    CHECK(track_delta_c9(cordic9(359), cordic9(359)) == 0);
}

TEST_CASE("turn: a half turn is signed, never larger than half a circle") {
    for (int degrees = 0; degrees < 360; degrees += 5) {
        const int16_t delta = track_delta_c9(cordic9(degrees + 180), cordic9(degrees));
        CAPTURE(degrees);
        CHECK(delta >= -256);
        CHECK(delta <= 256);
    }
}

TEST_CASE("turn: the rate is degrees per second, positive to the right" *
          doctest::test_suite("main")) {
    CHECK(turn_rate_dps(cordic9(90), cordic9(0), 1000) == 90);
    CHECK(turn_rate_dps(cordic9(0), cordic9(90), 1000) == -90);

    CHECK(turn_rate_dps(cordic9(105), cordic9(90), 1000) >= 14);
    CHECK(turn_rate_dps(cordic9(105), cordic9(90), 1000) <= 15);
    CHECK(turn_rate_dps(cordic9(120), cordic9(90), 2000) >= 14);
    CHECK(turn_rate_dps(cordic9(120), cordic9(90), 2000) <= 15);

    CHECK(turn_rate_dps(cordic9(5), cordic9(350), 1000) >= 14);
    CHECK(turn_rate_dps(cordic9(5), cordic9(350), 1000) <= 16);
    CHECK(turn_rate_dps(cordic9(350), cordic9(5), 1000) <= -14);
}

TEST_CASE("turn: straight and level is zero, and no interval is not a turn") {
    CHECK(turn_rate_dps(cordic9(90), cordic9(90), 1000) == 0);
    CHECK(turn_rate_dps(cordic9(90), cordic9(0), 0) == 0);
    CHECK(turn_rate_cdps(CentiDegrees(9000), CentiDegrees(9000), 1000) == 0);
    CHECK(turn_rate_cdps(CentiDegrees(9000), CentiDegrees(0), 0) == 0);
}

TEST_CASE("turn: a standard rate turn reads as three degrees a second, not two") {
    CHECK(turn_rate_dps(cordic9(93), cordic9(90), 1000) == 3);
    CHECK(turn_rate_dps(cordic9(90), cordic9(93), 1000) == -3);

    CHECK(turn_rate_cdps(CentiDegrees(9300), CentiDegrees(9000), 1000) == 300);
    CHECK(turn_rate_cdps(CentiDegrees(9000), CentiDegrees(9300), 1000) == -300);
    CHECK(turn_rate_cdps(CentiDegrees(12000), CentiDegrees(9000), 10000) == 300);

    CHECK(turn_rate_cdps(CentiDegrees(100), CentiDegrees(35800), 1000) == 300);
    CHECK(turn_rate_cdps(CentiDegrees(35800), CentiDegrees(100), 1000) == -300);
}
