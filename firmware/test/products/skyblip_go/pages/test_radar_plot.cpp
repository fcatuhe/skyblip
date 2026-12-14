#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/radar.h"
#include "test/support/glass_ink.h"
#include "test/support/glass_text.h"
#include "test/support/radar_rig.h"

using namespace skyblip::go;
using skyblip::ink_in;
using skyblip::reads_in;
using skyblip::traffic::Level;

constexpr int kPlotX = 100;
constexpr int kPlotY = 54;

RadarTarget abeam[1] = {{0, 3000, 0, Level::None}};

RadarSnapshot cruising(int32_t speed_mps) {
    RadarSnapshot snapshot = flying(0);
    snapshot.speed_mm_s = speed_mps * 1000;
    snapshot.target_count = 1;
    snapshot.targets = abeam;
    return snapshot;
}

int marks_in(const RadarSnapshot& snapshot, int x0, int y0, int x1, int y1) {
    RadarSnapshot still = snapshot;
    still.speed_mm_s = 0;
    const Glass with = radar(snapshot), without = radar(still);
    int count = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (with.get_pixel(x, y) && !without.get_pixel(x, y)) count++;
    return count;
}

RadarSnapshot one_target(RadarTarget* target) {
    RadarSnapshot snapshot = flying(0);
    snapshot.target_count = 1;
    snapshot.targets = target;
    return snapshot;
}

TEST_CASE("radar page: traffic is a blip, and the advisory fills it" *
          doctest::test_suite("main")) {
    RadarTarget level[1] = {{2 * kMetresPerNm, 0, 0, Level::None}};
    const Glass diamond = radar(one_target(level));
    CHECK_FALSE(diamond.get_pixel(kPlotX, kPlotY));
    CHECK(diamond.get_pixel(kPlotX - 7, kPlotY));
    CHECK(diamond.get_pixel(kPlotX + 7, kPlotY));
    CHECK(diamond.get_pixel(kPlotX, kPlotY - 7));
    CHECK(diamond.get_pixel(kPlotX, kPlotY + 7));

    RadarTarget above[1] = {{2 * kMetresPerNm, 0, 300, Level::None}};
    const Glass points_up = radar(one_target(above));
    CHECK(points_up.get_pixel(kPlotX, kPlotY - 7));
    CHECK(points_up.get_pixel(kPlotX - 8, kPlotY + 1));
    CHECK_FALSE(points_up.get_pixel(kPlotX, kPlotY + 3));

    RadarTarget below[1] = {{2 * kMetresPerNm, 0, -300, Level::None}};
    const Glass points_down = radar(one_target(below));
    for (int delta_y = -11; delta_y <= 11; delta_y++)
        for (int delta_x = -9; delta_x <= 9; delta_x++)
            CHECK(points_up.get_pixel(kPlotX + delta_x, kPlotY + delta_y) ==
                  points_down.get_pixel(kPlotX + delta_x, kPlotY - delta_y));

    RadarTarget advisory[1] = {{2 * kMetresPerNm, 0, 0, Level::Advisory}};
    const Glass filled = radar(one_target(advisory));
    CHECK(filled.get_pixel(kPlotX, kPlotY));
    CHECK(filled.get_pixel(kPlotX - 7, kPlotY));
    CHECK(ink_in(filled, kPlotX - 8, kPlotY - 8, kPlotX + 9, kPlotY + 9) >
          ink_in(diamond, kPlotX - 8, kPlotY - 8, kPlotX + 9, kPlotY + 9));
}

TEST_CASE("radar page: a target with no altitude is a ring, filled when it is an advisory") {
    RadarTarget unknown[1] = {{2 * kMetresPerNm, 0, 0, Level::None}};
    unknown[0].up_valid = false;
    const Glass ring = radar(one_target(unknown));
    CHECK_FALSE(ring.get_pixel(kPlotX, kPlotY));
    CHECK(ring.get_pixel(kPlotX - 5, kPlotY));
    CHECK(ring.get_pixel(kPlotX + 5, kPlotY));
    CHECK(ring.get_pixel(kPlotX, kPlotY - 5));
    CHECK_FALSE(ring.get_pixel(kPlotX, kPlotY - 7));
    CHECK_FALSE(ring.get_pixel(kPlotX - 7, kPlotY));

    unknown[0].alarm_level = Level::Advisory;
    const Glass disc = radar(one_target(unknown));
    CHECK(disc.get_pixel(kPlotX, kPlotY));
    CHECK(ink_in(disc, kPlotX - 6, kPlotY - 6, kPlotX + 7, kPlotY + 7) >
          ink_in(ring, kPlotX - 6, kPlotY - 6, kPlotX + 7, kPlotY + 7));
}

TEST_CASE("radar page: past the advisory's own altitude window the blip is the small one") {
    RadarTarget inside[1] = {
        {2 * kMetresPerNm, 0, skyblip::traffic::kAdvisoryAltitudeM, Level::None}};
    const Glass near = radar(one_target(inside));
    CHECK(near.get_pixel(kPlotX, kPlotY - 7));
    CHECK(near.get_pixel(kPlotX - 8, kPlotY + 1));

    RadarTarget outside[1] = {
        {2 * kMetresPerNm, 0, skyblip::traffic::kAdvisoryAltitudeM + 1, Level::None}};
    const Glass far = radar(one_target(outside));
    CHECK(far.get_pixel(kPlotX, kPlotY - 5));
    CHECK_FALSE(far.get_pixel(kPlotX, kPlotY - 7));
    CHECK(far.get_pixel(kPlotX - 6, kPlotY + 1));
    CHECK_FALSE(far.get_pixel(kPlotX - 8, kPlotY + 1));
}

TEST_CASE("radar page: a leader line runs the minute ahead of the target, out to the glass" *
          doctest::test_suite("main")) {
    RadarTarget north[1] = {{2 * kMetresPerNm, 0, 0, Level::None, 0, false, 30000, 0}};
    const Glass ahead = radar(one_target(north));
    CHECK(ahead.get_pixel(kPlotX, kPlotY - 16));
    CHECK(ahead.get_pixel(kPlotX, kPlotY - 22));
    CHECK_FALSE(ahead.get_pixel(kPlotX, kPlotY - 30));

    RadarTarget crossing[1] = {{2 * kMetresPerNm, 0, 0, Level::None, 0, false, 30000, 9000}};
    const Glass east = radar(one_target(crossing));
    CHECK(east.get_pixel(kPlotX + 20, kPlotY));
    CHECK_FALSE(east.get_pixel(kPlotX, kPlotY - 16));

    RadarTarget parked[1] = {{2 * kMetresPerNm, 0, 0, Level::None, 0, false, 0, 0}};
    CHECK_FALSE(radar(one_target(parked)).get_pixel(kPlotX, kPlotY - 16));

    RadarTarget fast[1] = {{(38 * kMetresPerNm) / 10, 0, 0, Level::None, 0, false, 100000, 0}};
    const Glass running_out = radar(one_target(fast));
    CHECK(running_out.get_pixel(kPlotX, 8));
    CHECK(running_out.get_pixel(kPlotX, 0));
}

TEST_CASE("radar page: a target faster than any aircraft still runs its leader to the rim") {
    RadarTarget fast[1] = {{kMetresPerNm / 2, 0, 0, Level::None, 0, false, 100000, 0}};
    RadarTarget absurd[1] = {{kMetresPerNm / 2, 0, 0, Level::None, 0, false, 16000000, 0}};
    RadarSnapshot snapshot = one_target(fast);
    snapshot.range_step = 0;
    const Glass plausible = radar(snapshot);
    snapshot.targets = absurd;
    const Glass implausible = radar(snapshot);

    int differing = 0;
    for (int y = 0; y < kGlassHeight; y++)
        for (int x = 0; x < kGlassWidth; x++)
            if (plausible.get_pixel(x, y) != implausible.get_pixel(x, y)) differing++;
    CHECK(differing == 0);
    CHECK(ink_in(implausible, kPlotX - 1, 10, kPlotX + 2, 40) > 0);
}

TEST_CASE("radar page: a formation is own-ship, counted by quadrant" *
          doctest::test_suite("main")) {
    RadarTarget flight[4] = {
        {900, 400, 0, Level::Advisory, 0, false, 40000, 9000, 0, false, true},
        {700, 600, 0, Level::Advisory, 0, false, 40000, 9000, 0, false, true},
        {-600, 500, 0, Level::Advisory, 0, false, 40000, 9000, 0, false, true},
        {-700, -400, 0, Level::Advisory, 0, false, 40000, 9000, 0, false, true},
    };
    RadarSnapshot snapshot = flying(0);
    snapshot.target_count = 4;
    snapshot.targets = flight;
    snapshot.formation_members = 4;
    const Glass canvas = radar(snapshot);

    CHECK(canvas.get_pixel(86, 100));
    CHECK(canvas.get_pixel(113, 100));
    CHECK(canvas.get_pixel(100, 86));
    CHECK(canvas.get_pixel(100, 113));
    CHECK_FALSE(canvas.get_pixel(87, 99));
    CHECK_FALSE(canvas.get_pixel(112, 99));

    CHECK(reads_in(canvas, "2", 106, 89, 111, 96, 1));
    CHECK(reads_in(canvas, "1", 89, 104, 94, 111, 1));
    CHECK(reads_in(canvas, "1", 106, 104, 111, 111, 1));
    CHECK(ink_in(canvas, 89, 89, 94, 96) == 0);

    RadarSnapshot apart = snapshot;
    apart.formation_members = 0;
    RadarTarget loose[4] = {flight[0], flight[1], flight[2], flight[3]};
    for (RadarTarget& target : loose) target.in_formation = false;
    apart.targets = loose;
    const Glass separate = radar(apart);
    CHECK(ink_in(separate, 100, 80, 120, 95) > ink_in(canvas, 100, 80, 120, 95));
    CHECK_FALSE(separate.get_pixel(86, 100));
    CHECK_FALSE(separate.get_pixel(113, 100));
}

TEST_CASE("radar page: a turning target's leader is its arc") {
    RadarTarget straight[1] = {{2 * kMetresPerNm, 0, 0, Level::None, 0, false, 30000, 0}};
    RadarTarget arcing[1] = {{2 * kMetresPerNm, 0, 0, Level::None, 0, false, 30000, 0, 200, true}};
    RadarSnapshot snapshot = flying(0);
    snapshot.target_count = 1;

    snapshot.targets = straight;
    const Glass tangent = radar(snapshot);
    snapshot.targets = arcing;
    const Glass curved = radar(snapshot);

    CHECK(tangent.get_pixel(kPlotX, kPlotY - 22));
    CHECK_FALSE(curved.get_pixel(kPlotX, kPlotY - 22));
    CHECK(ink_in(curved, kPlotX + 6, kPlotY - 12, kPlotX + 18, kPlotY) > 0);

    RadarTarget unknown[1] = {
        {2 * kMetresPerNm, 0, 0, Level::None, 0, false, 30000, 0, 200, false}};
    snapshot.targets = unknown;
    CHECK(radar(snapshot).get_pixel(kPlotX, kPlotY - 22));
}

TEST_CASE("radar page: traffic past the ring still draws, and the count stays on the ring") {
    RadarTarget beside[1] = {{0, (42 * kMetresPerNm) / 10, 0, Level::Advisory}};
    RadarSnapshot snapshot = flying(0);
    snapshot.speed_mm_s = 30000;
    snapshot.target_count = 1;
    snapshot.targets = beside;
    const Glass canvas = radar(snapshot);

    CHECK(canvas.get_pixel(196, 100));
    CHECK(canvas.get_pixel(192, 100));
    CHECK(reads_in(canvas, "0", 170, 170, 200, 200, 3));
    CHECK_FALSE(canvas.get_pixel(99, 77));

    RadarTarget behind[1] = {{-6500, -4000, -200, Level::None, 0, false, 30000, 2000}};
    RadarSnapshot low = snapshot;
    low.targets = behind;
    RadarSnapshot none = snapshot;
    none.target_count = 0;
    CHECK(ink_in(radar(low), 20, 150, 90, 199) > ink_in(radar(none), 20, 150, 90, 199));

    RadarTarget far_out[1] = {{0, 8 * kMetresPerNm, 0, Level::Advisory}};
    RadarSnapshot beyond = snapshot;
    beyond.targets = far_out;
    const Glass empty = radar(beyond);
    CHECK_FALSE(empty.get_pixel(196, 100));
    CHECK_FALSE(empty.get_pixel(192, 100));
    CHECK(reads_in(empty, "0", 170, 170, 200, 200, 3));
}

TEST_CASE("radar page: own-ship's track is a line, with a ball on each of the next two minutes") {
    const Glass canvas = radar(cruising(30));

    CHECK(canvas.get_pixel(99, 78));
    CHECK(canvas.get_pixel(100, 78));
    CHECK(canvas.get_pixel(97, 78));
    CHECK(canvas.get_pixel(102, 78));
    CHECK_FALSE(canvas.get_pixel(96, 78));
    CHECK_FALSE(canvas.get_pixel(103, 78));
    CHECK(canvas.get_pixel(100, 75));
    CHECK(canvas.get_pixel(100, 80));
    CHECK_FALSE(canvas.get_pixel(100, 74));
    CHECK_FALSE(canvas.get_pixel(97, 75));

    CHECK(canvas.get_pixel(100, 85));
    CHECK(canvas.get_pixel(100, 91));
    CHECK_FALSE(canvas.get_pixel(100, 92));

    CHECK(canvas.get_pixel(99, 85));
    CHECK_FALSE(canvas.get_pixel(98, 85));
    CHECK_FALSE(canvas.get_pixel(101, 85));
    CHECK(canvas.get_pixel(100, 83));
    CHECK_FALSE(canvas.get_pixel(99, 87));
    CHECK_FALSE(canvas.get_pixel(100, 87));

    CHECK(canvas.get_pixel(100, 56));
    CHECK(canvas.get_pixel(97, 56));
    CHECK(canvas.get_pixel(100, 65));
    CHECK_FALSE(canvas.get_pixel(100, 52));

    CHECK(radar(cruising(60)).get_pixel(97, 56));

    const Glass clipped = radar(cruising(80));
    CHECK(clipped.get_pixel(100, 41));
    CHECK(clipped.get_pixel(100, 12));
    CHECK_FALSE(clipped.get_pixel(97, 12));
    CHECK_FALSE(clipped.get_pixel(100, 10));

    CHECK_FALSE(radar(cruising(0)).get_pixel(100, 78));

    RadarSnapshot searching;
    searching.speed_mm_s = 30000;
    CHECK_FALSE(radar(searching).get_pixel(100, 78));
}

TEST_CASE("radar page: the vector rides own-ship's turn, not its nose") {
    RadarTarget behind[1] = {{-3000, 0, 0, Level::Advisory}};
    RadarSnapshot right = flying(0);
    right.speed_mm_s = 30000;
    right.target_count = 1;
    right.targets = behind;
    right.turn_cdps = 100;
    CHECK(radar(right).get_pixel(110, 82));
    CHECK(radar(right).get_pixel(131, 82));
    CHECK(marks_in(right, 60, 30, 99, 95) == 0);
    CHECK_FALSE(radar(right).get_pixel(100, 78));

    RadarSnapshot left = right;
    left.turn_cdps = -100;
    CHECK(radar(left).get_pixel(89, 82));
    CHECK(marks_in(left, 101, 30, 140, 95) == 0);

    RadarSnapshot straight_on = right;
    straight_on.turn_cdps = 0;
    CHECK(radar(straight_on).get_pixel(100, 78));

    RadarSnapshot circling = right;
    circling.turn_cdps = 600;
    CHECK(marks_in(circling, 0, 0, 200, 200) == 0);
}

TEST_CASE("radar page: own-ship's vector keeps off a plot with nothing on it") {
    RadarSnapshot alone = flying(0);
    alone.speed_mm_s = 30000;
    CHECK_FALSE(radar(alone).get_pixel(100, 78));
    CHECK_FALSE(radar(alone).get_pixel(100, 85));

    CHECK(radar(cruising(30)).get_pixel(100, 78));

    RadarTarget far_out[1] = {{40000, 0, 0, Level::None}};
    RadarSnapshot beyond = flying(0);
    beyond.speed_mm_s = 30000;
    beyond.target_count = 1;
    beyond.targets = far_out;
    CHECK_FALSE(radar(beyond).get_pixel(100, 78));
}

TEST_CASE("radar page: own-ship's vector keeps off a ring holding only the formation") {
    RadarTarget pair[2] = {{-60, -120, 10, Level::None, 0, false, 30000, 0, 0, false, true},
                           abeam[0]};
    RadarSnapshot together = flying(0);
    together.speed_mm_s = 30000;
    together.target_count = 1;
    together.targets = pair;
    together.formation_members = 1;
    CHECK(marks_in(together, 0, 0, 200, 200) == 0);

    RadarSnapshot with_traffic = together;
    with_traffic.target_count = 2;
    CHECK(radar(with_traffic).get_pixel(100, 78));
    CHECK(radar(with_traffic).get_pixel(97, 56));
}

TEST_CASE("radar page: a caret on the blip says climbing or sinking, past 500 fpm") {
    RadarTarget steady[1] = {{2 * kMetresPerNm, 0, 300, Level::Advisory, 0, true}};
    const Glass flat = radar(one_target(steady));
    CHECK_FALSE(flat.get_pixel(kPlotX, kPlotY - 11));
    CHECK_FALSE(flat.get_pixel(kPlotX, kPlotY + 11));

    RadarTarget slow[1] = {{2 * kMetresPerNm, 0, 300, Level::Advisory, 19, true}};
    CHECK_FALSE(radar(one_target(slow)).get_pixel(kPlotX, kPlotY - 11));

    RadarTarget climbing[1] = {{2 * kMetresPerNm, 0, 300, Level::Advisory, 20, true}};
    const Glass up = radar(one_target(climbing));
    CHECK(up.get_pixel(kPlotX, kPlotY - 11));
    CHECK(up.get_pixel(kPlotX - 7, kPlotY - 4));
    CHECK(up.get_pixel(kPlotX + 7, kPlotY - 4));

    RadarTarget sinking[1] = {{2 * kMetresPerNm, 0, 300, Level::Advisory, -20, true}};
    const Glass down = radar(one_target(sinking));
    CHECK(down.get_pixel(kPlotX, kPlotY + 11));
    CHECK_FALSE(down.get_pixel(kPlotX, kPlotY - 11));

    RadarTarget distant[1] = {{2 * kMetresPerNm, 0, 2000, Level::None, 20, true}};
    const Glass far = radar(one_target(distant));
    CHECK(far.get_pixel(kPlotX, kPlotY - 9));
    CHECK_FALSE(far.get_pixel(kPlotX, kPlotY - 11));

    RadarTarget silent[1] = {{2 * kMetresPerNm, 0, 300, Level::Advisory, 40, false}};
    CHECK_FALSE(radar(one_target(silent)).get_pixel(kPlotX, kPlotY - 11));
}
