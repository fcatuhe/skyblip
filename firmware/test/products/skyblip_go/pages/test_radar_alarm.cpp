#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/radar.h"
#include "test/support/glass_ink.h"
#include "test/support/radar_rig.h"

using namespace skyblip::go;
using skyblip::ink_in;
using skyblip::traffic::Level;

namespace {

int differing_in(const Glass& first, const Glass& second, int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            count += first.get_pixel(x, y) != second.get_pixel(x, y) ? 1 : 0;
    return count;
}

RadarSnapshot with_threat(RadarTarget* one, Level level) {
    RadarSnapshot snapshot = flying(0);
    one->alarm_level = level;
    snapshot.target_count = 1;
    snapshot.targets = one;
    return snapshot;
}

}

TEST_CASE("radar page: an alarm flashes a wedge on the bearing of the threat" *
          doctest::test_suite("main")) {
    RadarTarget east[1] = {{0, 1500, 0}};
    RadarSnapshot snapshot = with_threat(east, Level::Advisory);

    snapshot.alarm_flash = false;
    const Glass between = radar(snapshot);
    snapshot.alarm_flash = true;
    const Glass lit = radar(snapshot);

    CHECK(differing_in(between, lit, 130, 90, 190, 110) > 100);
    CHECK(differing_in(between, lit, 10, 90, 70, 110) == 0);
    CHECK(differing_in(between, lit, 88, 94, 112, 110) == 0);
}

TEST_CASE("radar page: the wedge opens 45 degrees each side of the bearing") {
    RadarTarget east[1] = {{0, 1500, 0}};
    RadarSnapshot snapshot = with_threat(east, Level::Advisory);

    snapshot.alarm_flash = false;
    const Glass between = radar(snapshot);
    snapshot.alarm_flash = true;
    const Glass lit = radar(snapshot);

    CHECK(differing_in(between, lit, 152, 53, 157, 58) == 25);
    CHECK(differing_in(between, lit, 140, 43, 145, 48) == 0);
}

TEST_CASE("radar page: the sector stops under the ring, which stays black through the flash") {
    RadarTarget east[1] = {{0, 1500, 0}};
    RadarSnapshot snapshot = with_threat(east, Level::Advisory);

    snapshot.alarm_flash = false;
    const Glass between = radar(snapshot);
    snapshot.alarm_flash = true;
    const Glass lit = radar(snapshot);

    CHECK(ink_in(lit, 190, 92, 192, 108) == 32);
    CHECK(differing_in(between, lit, 190, 92, 192, 108) == 0);
    CHECK(differing_in(between, lit, 189, 92, 190, 108) == 16);
}

TEST_CASE("radar page: a flashing sector keeps off the formation square, not the glass around it") {
    RadarTarget flight[2] = {
        {0, 3000, 0, Level::Advisory},
        {900, 400, 0, Level::Advisory, 0, false, 40000, 9000, 0, false, true},
    };
    RadarSnapshot snapshot = flying(0);
    snapshot.target_count = 2;
    snapshot.targets = flight;
    snapshot.formation_members = 1;

    snapshot.alarm_flash = false;
    const Glass between = radar(snapshot);
    snapshot.alarm_flash = true;
    const Glass lit = radar(snapshot);

    CHECK(differing_in(between, lit, 113, 91, 114, 109) == 0);
    CHECK(differing_in(between, lit, 88, 88, 112, 112) == 0);
    CHECK(differing_in(between, lit, 114, 95, 120, 105) == 60);
    CHECK(differing_in(between, lit, 112, 87, 113, 88) == 1);
}

TEST_CASE("radar page: the wedge is flashing by the time a target reads as a filled diamond") {
    for (const Level level : {Level::Advisory, Level::Advisory, Level::Advisory}) {
        RadarTarget east[1] = {{0, 1500, 0}};
        RadarSnapshot snapshot = with_threat(east, level);

        snapshot.alarm_flash = false;
        const Glass between = radar(snapshot);
        snapshot.alarm_flash = true;
        CHECK(differing_in(between, radar(snapshot), 130, 90, 190, 110) > 100);
    }

    RadarTarget quiet_one[1] = {{0, 1500, 0}};
    RadarSnapshot quiet = with_threat(quiet_one, Level::None);
    quiet.alarm_flash = false;
    const Glass off_phase = radar(quiet);
    quiet.alarm_flash = true;
    CHECK(differing_in(off_phase, radar(quiet), 0, 0, Glass::kWidth, Glass::kHeight) == 0);
}

TEST_CASE("radar page: a dismissed aircraft keeps its symbol and takes its sector with it") {
    RadarTarget east[1] = {{0, 1500, 0}};
    RadarSnapshot snapshot = with_threat(east, Level::Advisory);
    east[0].alarm_dismissed = true;

    snapshot.alarm_flash = false;
    const Glass held = radar(snapshot);
    snapshot.alarm_flash = true;
    CHECK(differing_in(held, radar(snapshot), 0, 0, Glass::kWidth, Glass::kHeight) == 0);

    RadarTarget quiet_one[1] = {{0, 1500, 0}};
    const Glass quiet = radar(with_threat(quiet_one, Level::None));
    CHECK(differing_in(quiet, held, 130, 90, 190, 110) == 0);
    CHECK(differing_in(quiet, held, 0, 120, Glass::kWidth, 171) == 0);
}

TEST_CASE("radar page: every graded aircraft flashes a sector of its own") {
    RadarTarget pair[2] = {{0, 1500, 0}, {0, -1500, 0}};
    pair[1].alarm_level = Level::Advisory;
    RadarSnapshot snapshot = with_threat(pair, Level::Advisory);
    snapshot.target_count = 2;

    snapshot.alarm_flash = false;
    const Glass between = radar(snapshot);
    snapshot.alarm_flash = true;
    const Glass lit = radar(snapshot);

    CHECK(differing_in(between, lit, 130, 90, 190, 110) > 100);
    CHECK(differing_in(between, lit, 10, 90, 70, 110) > 100);

    pair[1].alarm_dismissed = true;
    snapshot.alarm_flash = false;
    const Glass one_left = radar(snapshot);
    snapshot.alarm_flash = true;
    CHECK(differing_in(one_left, radar(snapshot), 130, 90, 190, 110) > 100);
    CHECK(differing_in(one_left, radar(snapshot), 10, 90, 70, 110) == 0);
}

TEST_CASE("radar page: a threat astern flashes its wedge down to the ring, around the range") {
    RadarTarget behind[1] = {{-1500, 0, 0}};
    RadarSnapshot snapshot = with_threat(behind, Level::Advisory);

    snapshot.alarm_flash = false;
    const Glass between = radar(snapshot);
    snapshot.alarm_flash = true;
    const Glass lit = radar(snapshot);

    CHECK(differing_in(between, lit, 90, 130, 110, 165) > 100);
    CHECK(differing_in(between, lit, 62, 175, 80, 190) > 100);

    CHECK(differing_in(between, lit, 85, 179, 115, 198) == 0);
    CHECK(differing_in(between, lit, 84, 178, 85, 179) == 1);

    snapshot.flight_seconds = 10 * 3600 + 59 * 60;
    snapshot.alarm_flash = false;
    const Glass long_flight = radar(snapshot);
    snapshot.alarm_flash = true;
    CHECK(differing_in(long_flight, radar(snapshot), 4, 182, 62, 196) == 0);
}
