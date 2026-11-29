#include <cmath>
#include <cstring>

#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/sixpack.h"

using namespace skyblip::go;

namespace {
struct Tile {
    int centre_x, centre_y;
};
const Tile kTiles[6] = {{34, 67}, {100, 67}, {166, 67}, {34, 133}, {100, 133}, {166, 133}};

const int kValueScale = 2;
int value_y(const Tile& tile) {
    return tile.centre_y < 100 ? tile.centre_y - 31 - 7 - 7 * kValueScale : tile.centre_y + 31 + 7;
}

const int kFaceRadius = 20;
const int kBandRadius = 27;

bool ink_at(const Glass& canvas, Tile tile, double degrees, int radius = kFaceRadius) {
    const double radians = degrees * 3.14159265358979 / 180.0;
    const int x = tile.centre_x + static_cast<int>(std::lround(radius * std::sin(radians)));
    const int y = tile.centre_y - static_cast<int>(std::lround(radius * std::cos(radians)));
    for (int delta_y = -1; delta_y <= 1; delta_y++)
        for (int delta_x = -1; delta_x <= 1; delta_x++)
            if (canvas.get_pixel(x + delta_x, y + delta_y)) return true;
    return false;
}

bool title_matches(const Glass& canvas, Tile tile, const char* text) {
    const int y0 =
        tile.centre_y < 100 ? value_y(tile) - 4 - 7 : value_y(tile) + 7 * kValueScale + 4;
    Glass expected;
    expected.clear(true);
    int count = 0;
    while (text[count]) count++;
    expected.draw_text(tile.centre_x - (count * 6) / 2, y0, text, true, 1);
    for (int y = y0; y < y0 + 7; y++)
        for (int x = tile.centre_x - 32; x <= tile.centre_x + 32; x++)
            if (canvas.get_pixel(x, y) != expected.get_pixel(x, y)) return false;
    return true;
}

int black_in(const Glass& canvas, Tile tile, int radius) {
    int count = 0;
    for (int y = tile.centre_y - radius; y <= tile.centre_y + radius; y++)
        for (int x = tile.centre_x - radius; x <= tile.centre_x + radius; x++)
            if (canvas.get_pixel(x, y)) count++;
    return count;
}

bool value_matches(const Glass& canvas, Tile tile, const char* text) {
    const int y0 = value_y(tile);
    Glass expected;
    expected.clear(true);
    int count = 0;
    while (text[count]) count++;
    expected.draw_text(tile.centre_x - (count * 6 * kValueScale) / 2, y0, text, true, kValueScale);
    for (int y = y0; y < y0 + 7 * kValueScale; y++)
        for (int x = tile.centre_x - 32; x <= tile.centre_x + 32; x++)
            if (canvas.get_pixel(x, y) != expected.get_pixel(x, y)) return false;
    return true;
}

bool level_matches(const Glass& canvas, const char* hundreds, const char* feet) {
    const Tile tile = kTiles[1];
    const int y0 = value_y(tile);
    const int hundreds_width =
        static_cast<int>(std::strlen(hundreds)) * 6 * kValueScale - kValueScale;
    const int width = hundreds_width + 2 + static_cast<int>(std::strlen(feet)) * 6 - 1;
    const int left = tile.centre_x - width / 2;
    Glass expected;
    expected.clear(true);
    expected.draw_text(left, y0, hundreds, true, kValueScale);
    expected.draw_text(left + hundreds_width + 2, y0 + 7, feet, true, 1);
    for (int y = y0; y < y0 + 7 * kValueScale; y++)
        for (int x = tile.centre_x - 32; x <= tile.centre_x + 32; x++)
            if (canvas.get_pixel(x, y) != expected.get_pixel(x, y)) return false;
    return true;
}

SixPackSnapshot flying() {
    SixPackSnapshot snapshot;
    snapshot.fix_valid = true;
    snapshot.units = skyblip::go::Units::Nautical;
    snapshot.speed_kt = 90;
    snapshot.altitude_ft = 3450;
    snapshot.climb_fpm = 500;
    snapshot.climb_valid = true;
    snapshot.track_deg = 270;
    snapshot.turn_cdps = 300;
    snapshot.pressure_altitude_ft = 3280;
    snapshot.pressure_altitude_valid = true;
    return snapshot;
}
}

TEST_CASE("sixpack page: six dials are drawn, each with its own needle") {
    const SixPackSnapshot snapshot = flying();

    Glass canvas;
    draw_sixpack(canvas, snapshot);
    for (const Tile& tile : kTiles) CHECK(black_in(canvas, tile, 30) > 60);
}

TEST_CASE("sixpack page: without a fix the needles park at zero and the numbers withhold") {
    SixPackSnapshot none;
    Glass canvas;
    draw_sixpack(canvas, none);

    for (const Tile& tile : kTiles) CHECK(black_in(canvas, tile, 30) > 60);

    CHECK(canvas.get_pixel(kTiles[0].centre_x, kTiles[0].centre_y + kFaceRadius));
    CHECK_FALSE(canvas.get_pixel(kTiles[0].centre_x - 1, kTiles[0].centre_y + kFaceRadius));
    CHECK(canvas.get_pixel(kTiles[2].centre_x, kTiles[2].centre_y - kFaceRadius));
    CHECK_FALSE(canvas.get_pixel(kTiles[2].centre_x - 2, kTiles[2].centre_y - kFaceRadius));
    CHECK(ink_at(canvas, kTiles[5], -90));
    CHECK(ink_at(canvas, kTiles[3], 90));
    CHECK(ink_at(canvas, kTiles[3], -90));

    for (const Tile& tile : kTiles) CHECK(value_matches(canvas, tile, "---"));
}

TEST_CASE("sixpack page: a baro vertical speed reads on without a fix") {
    SixPackSnapshot searching;
    searching.climb_fpm = -1000;
    searching.climb_valid = true;
    Glass canvas;
    draw_sixpack(canvas, searching);

    CHECK(value_matches(canvas, kTiles[5], "-1000"));
    CHECK(canvas.get_pixel(kTiles[5].centre_x, kTiles[5].centre_y + kFaceRadius));
    CHECK(value_matches(canvas, kTiles[0], "---"));
    CHECK(value_matches(canvas, kTiles[2], "---"));

    SixPackSnapshot blind = searching;
    blind.climb_valid = false;
    Glass none;
    draw_sixpack(none, blind);
    CHECK(value_matches(none, kTiles[5], "---"));
    CHECK(none.get_pixel(kTiles[5].centre_x - kFaceRadius, kTiles[5].centre_y));
}

TEST_CASE("sixpack page: a fix lost in flight withholds the dials and leaves the flight level") {
    SixPackSnapshot lost = flying();
    lost.fix_valid = false;
    Glass canvas;
    draw_sixpack(canvas, lost);
    CHECK(level_matches(canvas, "032", "80"));
    CHECK(value_matches(canvas, kTiles[0], "---"));
}

TEST_CASE("sixpack page: needles move with the data they show") {
    SixPackSnapshot before;
    before.fix_valid = true;
    before.units = skyblip::go::Units::Nautical;
    before.speed_kt = 40;
    before.altitude_ft = 1200;
    before.track_deg = 0;
    SixPackSnapshot after = before;
    after.speed_kt = 140;
    after.altitude_ft = 1900;
    after.track_deg = 180;

    Glass before_glass, after_glass;
    draw_sixpack(before_glass, before);
    draw_sixpack(after_glass, after);

    bool differs[6] = {};
    for (int i = 0; i < 6; i++) {
        for (int y = kTiles[i].centre_y - 28; y <= kTiles[i].centre_y + 28 && !differs[i]; y++)
            for (int x = kTiles[i].centre_x - 28; x <= kTiles[i].centre_x + 28; x++)
                if (before_glass.get_pixel(x, y) != after_glass.get_pixel(x, y)) {
                    differs[i] = true;
                    break;
                }
    }
    CHECK(differs[0]);
    CHECK(differs[2]);
    CHECK(differs[4]);
}

TEST_CASE("sixpack page: the altimeter reads like a three-pointer, the card like a compass") {
    SixPackSnapshot snapshot;
    snapshot.fix_valid = true;
    snapshot.units = skyblip::go::Units::Nautical;
    snapshot.altitude_ft = 2500;
    Glass canvas;
    draw_sixpack(canvas, snapshot);

    const Tile altitude = kTiles[2];
    CHECK(canvas.get_pixel(altitude.centre_x, altitude.centre_y + 20));
    CHECK(canvas.get_pixel(altitude.centre_x + 12, altitude.centre_y));
    CHECK_FALSE(canvas.get_pixel(altitude.centre_x + 20, altitude.centre_y));
    CHECK_FALSE(canvas.get_pixel(altitude.centre_x, altitude.centre_y - 20));

    SixPackSnapshot west = snapshot;
    west.track_deg = 270;
    Glass west_glass;
    draw_sixpack(west_glass, west);
    const Tile heading = kTiles[4];
    int right = 0, left = 0;
    for (int y = heading.centre_y - 8; y <= heading.centre_y + 8; y++)
        for (int offset = 12; offset <= 24; offset++) {
            if (west_glass.get_pixel(heading.centre_x + offset, y)) right++;
            if (west_glass.get_pixel(heading.centre_x - offset, y)) left++;
        }
    CHECK(right > left);
}

TEST_CASE("sixpack page: the unit setting decides the speed dial, and only the speed dial") {
    SixPackSnapshot nautical;
    nautical.fix_valid = true;
    nautical.units = skyblip::go::Units::Nautical;
    nautical.speed_kt = 90;
    nautical.altitude_ft = 3450;
    nautical.climb_fpm = 500;
    nautical.climb_valid = true;
    nautical.track_deg = 7;
    nautical.pressure_altitude_ft = 3450;
    nautical.pressure_altitude_valid = true;
    SixPackSnapshot metric = nautical;
    metric.units = skyblip::go::Units::Metric;

    Glass nautical_glass, metric_glass;
    draw_sixpack(nautical_glass, nautical);
    draw_sixpack(metric_glass, metric);

    CHECK(value_matches(nautical_glass, kTiles[0], "90"));
    CHECK(value_matches(metric_glass, kTiles[0], "167"));

    const Glass* faces[2] = {&nautical_glass, &metric_glass};
    for (const Glass* canvas : faces) {
        CHECK(value_matches(*canvas, kTiles[2], "3450"));
        CHECK(value_matches(*canvas, kTiles[5], "+500"));
        CHECK(value_matches(*canvas, kTiles[4], "007"));
        CHECK(level_matches(*canvas, "034", "50"));
    }
    for (int i = 1; i < 6; i++)
        CHECK(black_in(metric_glass, kTiles[i], 30) == black_in(nautical_glass, kTiles[i], 30));
}

TEST_CASE("sixpack page: the middle number is the flight level, its feet small beside it" *
          doctest::test_suite("main")) {
    Glass canvas;
    draw_sixpack(canvas, flying());
    CHECK(title_matches(canvas, kTiles[1], "FL"));
    CHECK(level_matches(canvas, "032", "80"));

    SixPackSnapshot high = flying();
    high.pressure_altitude_ft = 12478;
    Glass high_glass;
    draw_sixpack(high_glass, high);
    CHECK(level_matches(high_glass, "124", "80"));

    high.pressure_altitude_ft = 12495;
    Glass rounded_glass;
    draw_sixpack(rounded_glass, high);
    CHECK(level_matches(rounded_glass, "125", "00"));
}

TEST_CASE("sixpack page: a pressure altitude below sea level keeps its sign before two digits") {
    SixPackSnapshot low = flying();
    low.pressure_altitude_ft = -457;
    Glass canvas;
    draw_sixpack(canvas, low);
    CHECK(level_matches(canvas, "-04", "60"));
}

TEST_CASE("sixpack page: no barometer withholds the flight level and keeps its title") {
    SixPackSnapshot blind = flying();
    blind.pressure_altitude_valid = false;
    Glass canvas;
    draw_sixpack(canvas, blind);
    CHECK(title_matches(canvas, kTiles[1], "FL"));
    CHECK(value_matches(canvas, kTiles[1], "---"));
    CHECK(value_matches(canvas, kTiles[2], "3450"));
}

TEST_CASE("sixpack page: the track says it is from true north, as no compass is aboard") {
    Glass canvas;
    draw_sixpack(canvas, flying());
    CHECK(title_matches(canvas, kTiles[4], "TRK TRUE"));
}

TEST_CASE("sixpack page: the turn coordinator flies an aeroplane between four marks") {
    const Tile turn = kTiles[3];
    SixPackSnapshot level = flying();
    level.turn_cdps = 0;
    Glass canvas;
    draw_sixpack(canvas, level);

    CHECK(canvas.get_pixel(turn.centre_x - 22, turn.centre_y));
    CHECK(canvas.get_pixel(turn.centre_x + 22, turn.centre_y));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x + 24, turn.centre_y));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x + 7, turn.centre_y + 1));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x + 7, turn.centre_y - 1));
    CHECK(canvas.get_pixel(turn.centre_x, turn.centre_y - 6));
    CHECK(canvas.get_pixel(turn.centre_x - 8, turn.centre_y - 3));
    CHECK(canvas.get_pixel(turn.centre_x + 8, turn.centre_y - 3));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x, turn.centre_y + 6));

    CHECK(canvas.get_pixel(turn.centre_x - 27, turn.centre_y));
    CHECK(canvas.get_pixel(turn.centre_x + 27, turn.centre_y));
    CHECK(canvas.get_pixel(turn.centre_x - 25, turn.centre_y + 9));
    CHECK(canvas.get_pixel(turn.centre_x + 25, turn.centre_y + 9));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x, turn.centre_y - 27));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x - 25, turn.centre_y - 9));
}

TEST_CASE("sixpack page: the ball sits between its cage lines, and is absent without a reading") {
    const Tile turn = kTiles[3];
    SixPackSnapshot coordinated = flying();
    coordinated.inclinometer_fitted = true;
    coordinated.lateral_valid = true;
    Glass canvas;
    draw_sixpack(canvas, coordinated);

    CHECK(canvas.get_pixel(turn.centre_x - 6, turn.centre_y + 18));
    CHECK(canvas.get_pixel(turn.centre_x + 6, turn.centre_y + 18));
    CHECK(canvas.get_pixel(turn.centre_x, turn.centre_y + 18));

    SixPackSnapshot skidding = coordinated;
    skidding.lateral_mg = 200;
    Glass skidding_glass;
    draw_sixpack(skidding_glass, skidding);
    CHECK(skidding_glass.get_pixel(turn.centre_x + 16, turn.centre_y + 18));
    CHECK_FALSE(skidding_glass.get_pixel(turn.centre_x - 2, turn.centre_y + 18));

    SixPackSnapshot warming = coordinated;
    warming.lateral_valid = false;
    Glass blind;
    draw_sixpack(blind, warming);
    CHECK(blind.get_pixel(turn.centre_x - 6, turn.centre_y + 18));
    CHECK_FALSE(blind.get_pixel(turn.centre_x, turn.centre_y + 18));

    Glass plain;
    draw_sixpack(plain, flying());
    for (int x = -16; x <= 16; x++)
        for (int y = 13; y <= 23; y++)
            CHECK_FALSE(plain.get_pixel(turn.centre_x + x, turn.centre_y + y));
}

TEST_CASE("sixpack page: the turn coordinator puts a standard rate turn on its index marks") {
    const Tile turn = kTiles[3];
    SixPackSnapshot right = flying();
    Glass canvas;
    draw_sixpack(canvas, right);
    CHECK(canvas.get_pixel(turn.centre_x + 21, turn.centre_y + 8));
    CHECK_FALSE(canvas.get_pixel(turn.centre_x + 21, turn.centre_y));

    SixPackSnapshot left = flying();
    left.turn_cdps = -300;
    Glass left_glass;
    draw_sixpack(left_glass, left);
    CHECK(left_glass.get_pixel(turn.centre_x - 21, turn.centre_y + 8));

    SixPackSnapshot fast = flying();
    fast.speed_kt = 160;
    Glass full_glass;
    draw_sixpack(full_glass, fast);
    CHECK(full_glass.get_pixel(turn.centre_x + 21, turn.centre_y + 8));
}

TEST_CASE("sixpack page: the horizon carries two wing bars and a dot, clear of each other") {
    const Tile attitude = kTiles[1];
    SixPackSnapshot climbing = flying();
    climbing.turn_cdps = 0;
    climbing.climb_fpm = 1000;
    Glass canvas;
    draw_sixpack(canvas, climbing);

    for (int i = 7; i <= 20; i++) {
        CHECK(canvas.get_pixel(attitude.centre_x - i, attitude.centre_y));
        CHECK(canvas.get_pixel(attitude.centre_x + i, attitude.centre_y));
    }
    for (int i = 3; i <= 6; i++) {
        CHECK_FALSE(canvas.get_pixel(attitude.centre_x - i, attitude.centre_y));
        CHECK_FALSE(canvas.get_pixel(attitude.centre_x + i, attitude.centre_y));
    }
    for (int delta_y = -2; delta_y <= 2; delta_y++)
        for (int delta_x = -2; delta_x <= 2; delta_x++)
            CHECK(canvas.get_pixel(attitude.centre_x + delta_x, attitude.centre_y + delta_y) ==
                  (delta_x * delta_x + delta_y * delta_y < 8));
    CHECK_FALSE(canvas.get_pixel(attitude.centre_x - 21, attitude.centre_y));
    CHECK_FALSE(canvas.get_pixel(attitude.centre_x + 21, attitude.centre_y));
}

TEST_CASE("sixpack page: a track due north reads 360") {
    SixPackSnapshot snapshot = flying();
    snapshot.track_deg = 0;
    Glass canvas;
    draw_sixpack(canvas, snapshot);
    CHECK(value_matches(canvas, kTiles[4], "360"));

    snapshot.track_deg = 359;
    Glass f359;
    draw_sixpack(f359, snapshot);
    CHECK(value_matches(f359, kTiles[4], "359"));
}

TEST_CASE("sixpack page: the horizon banks with the turn and pitches with climb" *
          doctest::test_suite("main")) {
    SixPackSnapshot level = flying();
    level.speed_kt = 100;
    level.turn_cdps = 0;
    level.climb_fpm = 0;
    SixPackSnapshot turning = level;
    turning.turn_cdps = 300;
    SixPackSnapshot climbing = level;
    climbing.climb_fpm = 1000;

    Glass level_glass, turning_glass, climbing_glass;
    draw_sixpack(level_glass, level);
    draw_sixpack(turning_glass, turning);
    draw_sixpack(climbing_glass, climbing);

    const Tile attitude = kTiles[1];
    CHECK(black_in(turning_glass, attitude, 28) != black_in(level_glass, attitude, 28));
    CHECK(black_in(climbing_glass, attitude, 28) < black_in(level_glass, attitude, 28));

    SixPackSnapshot higher = level;
    higher.pressure_altitude_ft = 9500;
    Glass higher_glass;
    draw_sixpack(higher_glass, higher);
    CHECK(black_in(higher_glass, attitude, 28) == black_in(level_glass, attitude, 28));
    CHECK(level_matches(higher_glass, "095", "00"));
}

TEST_CASE("sixpack page: the speed dial rests at the bottom and stands 100 kt straight up") {
    const Tile asi = kTiles[0];
    SixPackSnapshot snapshot = flying();
    snapshot.speed_kt = 100;
    Glass canvas;
    draw_sixpack(canvas, snapshot);
    CHECK(canvas.get_pixel(asi.centre_x, asi.centre_y - kFaceRadius));
    CHECK_FALSE(canvas.get_pixel(asi.centre_x - 2, asi.centre_y - kFaceRadius));
    CHECK_FALSE(canvas.get_pixel(asi.centre_x + 2, asi.centre_y - kFaceRadius));

    SixPackSnapshot stopped = snapshot;
    stopped.speed_kt = 0;
    Glass skidding_glass;
    draw_sixpack(skidding_glass, stopped);
    CHECK(skidding_glass.get_pixel(asi.centre_x, asi.centre_y + kBandRadius));
    CHECK_FALSE(skidding_glass.get_pixel(asi.centre_x - 2, asi.centre_y + kBandRadius));
    CHECK_FALSE(skidding_glass.get_pixel(asi.centre_x + 2, asi.centre_y + kBandRadius));
}

TEST_CASE("sixpack page: the speed dial shades the arc past 180 kt, and nothing below it") {
    const Tile asi = kTiles[0];
    SixPackSnapshot snapshot = flying();
    Glass canvas;
    draw_sixpack(canvas, snapshot);
    CHECK(ink_at(canvas, asi, -18));
    CHECK(ink_at(canvas, asi, 162, kBandRadius));
    CHECK_FALSE(ink_at(canvas, asi, -160, kBandRadius));
    CHECK_FALSE(ink_at(canvas, asi, -110, kBandRadius));
    CHECK_FALSE(ink_at(canvas, asi, 60, kBandRadius));
}

TEST_CASE(
    "sixpack page: the vertical speed dial stands a 1000 climb up and hangs a 1000 descent down") {
    const Tile vsi = kTiles[5];
    SixPackSnapshot snapshot = flying();

    snapshot.climb_fpm = 1000;
    Glass up;
    draw_sixpack(up, snapshot);
    CHECK(up.get_pixel(vsi.centre_x, vsi.centre_y - kFaceRadius));
    CHECK_FALSE(up.get_pixel(vsi.centre_x + 3, vsi.centre_y - kFaceRadius));
    CHECK_FALSE(up.get_pixel(vsi.centre_x - 3, vsi.centre_y - kFaceRadius));

    snapshot.climb_fpm = -1000;
    Glass down;
    draw_sixpack(down, snapshot);
    CHECK(down.get_pixel(vsi.centre_x, vsi.centre_y + kFaceRadius));
    CHECK_FALSE(down.get_pixel(vsi.centre_x + 3, vsi.centre_y + kFaceRadius));
    CHECK_FALSE(down.get_pixel(vsi.centre_x - 3, vsi.centre_y + kFaceRadius));

    snapshot.climb_fpm = 0;
    Glass level;
    draw_sixpack(level, snapshot);
    CHECK(level.get_pixel(vsi.centre_x - kFaceRadius, vsi.centre_y));
    CHECK_FALSE(level.get_pixel(vsi.centre_x - kFaceRadius, vsi.centre_y + 3));
}

TEST_CASE("sixpack page: the vertical speed dial is marked every 500 fpm and shaded past 2000") {
    const Tile vsi = kTiles[5];
    SixPackSnapshot snapshot = flying();
    snapshot.climb_fpm = 1000;
    Glass canvas;
    draw_sixpack(canvas, snapshot);

    const double marks[] = {-90, -45, 0, 40, 80, -135, 180, 140, 100};
    for (double mark : marks) CHECK(ink_at(canvas, vsi, mark, 29));
    const double gaps[] = {-67.5, 20, -112.5, 160};
    for (double gap : gaps) CHECK_FALSE(ink_at(canvas, vsi, gap, 29));

    CHECK(ink_at(canvas, vsi, 90, kBandRadius));
    CHECK_FALSE(ink_at(canvas, vsi, -90));

    CHECK_FALSE(ink_at(canvas, vsi, 72, kBandRadius));
    CHECK_FALSE(ink_at(canvas, vsi, 108, kBandRadius));
}

TEST_CASE("sixpack page: a zero rate carries no sign") {
    SixPackSnapshot snapshot = flying();
    snapshot.turn_cdps = 0;
    snapshot.climb_fpm = 0;
    Glass canvas;
    draw_sixpack(canvas, snapshot);
    CHECK(value_matches(canvas, kTiles[3], "0"));
    CHECK(value_matches(canvas, kTiles[5], "0"));

    snapshot.turn_cdps = -200;
    snapshot.climb_fpm = -200;
    Glass signed_glass;
    draw_sixpack(signed_glass, snapshot);
    CHECK(value_matches(signed_glass, kTiles[3], "-2"));
    CHECK(value_matches(signed_glass, kTiles[5], "-200"));

    snapshot.climb_fpm = -4;
    Glass jitter;
    draw_sixpack(jitter, snapshot);
    CHECK(value_matches(jitter, kTiles[5], "0"));
}

TEST_CASE("sixpack page: the vertical speed figure moves in tens of feet a minute") {
    SixPackSnapshot snapshot = flying();
    snapshot.climb_fpm = -243;
    Glass canvas;
    draw_sixpack(canvas, snapshot);
    CHECK(value_matches(canvas, kTiles[5], "-240"));
}
