#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/radar.h"
#include "test/support/glass_ink.h"
#include "test/support/glass_text.h"
#include "test/support/radar_rig.h"

using namespace skyblip::go;
using skyblip::ink_in;
using skyblip::reads_in;
using skyblip::traffic::Level;

namespace {

constexpr int kBannerHeight = skyblip::ui::kCharacterHeight * 2;

int banner_top(const Glass& glass, const char* word) {
    for (int top = 0; top + kBannerHeight <= kGlassHeight; top++)
        if (reads_in(glass, word, 40, top, 160, top + kBannerHeight, 2)) return top;
    return -1;
}

}

TEST_CASE("radar page: renders rings, own symbol and plots targets") {
    Glass canvas;
    RadarTarget targets[2] = {
        {2000, 0, 100, Level::Advisory},
        {0, -3000, -100, Level::Advisory},
    };
    {
        RadarTarget pair[2] = {{0, 4000, 0, Level::Advisory}, {0, -4000, 0, Level::Advisory}};
        RadarSnapshot pair_snapshot;
        pair_snapshot.fix_valid = true;
        pair_snapshot.range_step = 3;
        pair_snapshot.target_count = 2;
        pair_snapshot.targets = pair;
        Glass pair_glass;
        draw_radar(pair_glass, pair_snapshot);
        int east = -1, west = -1;
        for (int x = 100; x < 200; x++)
            if (pair_glass.get_pixel(x, 99)) {
                east = x;
                break;
            }
        for (int x = 99; x >= 0; x--)
            if (pair_glass.get_pixel(x, 99)) {
                west = x;
                break;
            }
        CHECK(east - 100 == 99 - west);
    }
    RadarSnapshot snapshot;
    snapshot.fix_valid = true;
    snapshot.range_step = 3;
    snapshot.target_count = 2;
    snapshot.targets = targets;
    draw_radar(canvas, snapshot);
    CHECK(canvas.count_black() > 100);

    Glass no_fix_glass;
    RadarSnapshot no_fix;
    no_fix.fix_valid = false;
    draw_radar(no_fix_glass, no_fix);
    CHECK(no_fix_glass.count_black() > 0);
}

TEST_CASE("radar page: everything is centred on the 99|100 point, not on a pixel") {
    Glass canvas;
    RadarSnapshot snapshot;
    draw_radar(canvas, snapshot);
    CHECK(canvas.get_pixel(99, 99));
    CHECK(canvas.get_pixel(100, 99));
    CHECK(canvas.get_pixel(99, 100));
    CHECK(canvas.get_pixel(100, 100));
    int mismatches = 0;
    for (int y = 88; y < 118; y++)
        for (int tick = 0; tick < 14; tick++)
            if (canvas.get_pixel(99 - tick, y) != canvas.get_pixel(100 + tick, y)) mismatches++;
    CHECK(mismatches == 0);
    int widest = 0, widest_row = -1;
    for (int y = 88; y < 118; y++) {
        int count = 0;
        for (int x = 86; x < 114; x++) count += canvas.get_pixel(x, y) ? 1 : 0;
        if (count > widest) {
            widest = count;
            widest_row = y;
        }
    }
    CHECK(widest_row == 99);
    int left = -1, right = -1, top = -1, bottom = -1;
    for (int x = 0; x < 200; x++)
        if (canvas.get_pixel(x, 99)) {
            if (left < 0) left = x;
            right = x;
        }
    for (int y = 0; y < 200; y++)
        if (canvas.get_pixel(50, y)) {
            if (top < 0) top = y;
            bottom = y;
        }
    CHECK(left == 199 - right);
    CHECK(top == 199 - bottom);
}

TEST_CASE("radar page: the range ring is one unbroken stroke, and the only ring on the glass") {
    Glass canvas;
    draw_radar(canvas, flying(0));
    int thinnest = 200, thickest = 0, inside_ink = 0;
    for (int y = 60; y <= 140; y++) {
        int stroke = 0;
        for (int x = 0; x < 20; x++) stroke += canvas.get_pixel(x, y) ? 1 : 0;
        thinnest = stroke < thinnest ? stroke : thinnest;
        thickest = stroke > thickest ? stroke : thickest;
        for (int x = 20; x < 80; x++) inside_ink += canvas.get_pixel(x, y) ? 1 : 0;
    }
    CHECK(thinnest >= 2);
    CHECK(thickest <= 4);
    CHECK(inside_ink == 0);

    int speckles = 0;
    for (int y = 1; y < 170; y++)
        for (int x = 1; x < 199; x++) {
            if (!canvas.get_pixel(x, y)) continue;
            const int delta_x = x < 100 ? 99 - x : x - 100, delta_y = y < 100 ? 99 - y : y - 100;
            const int distance_squared = delta_x * delta_x + delta_y * delta_y;
            if (distance_squared < 80 * 80 || distance_squared > 95 * 95) continue;
            const int neighbours = canvas.get_pixel(x - 1, y) + canvas.get_pixel(x + 1, y) +
                                   canvas.get_pixel(x, y - 1) + canvas.get_pixel(x, y + 1);
            if (neighbours < 2) speckles++;
        }
    CHECK(speckles == 0);
}

TEST_CASE("radar page: the plot turns with the track, so what is ahead is up the glass" *
          doctest::test_suite("main")) {
    RadarTarget east[1] = {{0, 2 * kMetresPerNm, 0, Level::Advisory}};
    RadarSnapshot flying_east = flying(90);
    flying_east.target_count = 1;
    flying_east.targets = east;
    const Glass ahead = radar(flying_east);

    CHECK(ahead.get_pixel(99, 99 - 46 + 1 - 2));
    CHECK(ahead.get_pixel(100, 99 - 46 + 1 - 2));
    CHECK_FALSE(ahead.get_pixel(100 + 46 + 2, 100));

    RadarSnapshot flying_north = flying_east;
    flying_north.track_cdeg = 0;
    const Glass beam = radar(flying_north);
    CHECK(beam.get_pixel(100 + 46 + 2, 100));
    CHECK_FALSE(beam.get_pixel(99, 99 - 46 + 1 - 2));
}

TEST_CASE("radar page: the flight time reads in the bottom-left, and dashes before a flight") {
    CHECK(reads_in(radar(flying(47)), "0:42", 0, 176, 60, 198, 2));

    RadarSnapshot long_flight = flying(47);
    long_flight.flight_seconds = 3 * 3600 + 7 * 60 + 59;
    CHECK(reads_in(radar(long_flight), "3:07", 0, 176, 60, 198, 2));

    RadarSnapshot no_fix;
    CHECK(reads_in(radar(no_fix), "-:--", 0, 176, 60, 198, 2));

    CHECK_FALSE(reads_in(radar(flying(47)), "0:42", 40, 0, 160, 90, 2));
}

TEST_CASE("radar page: a finished flight carries its seconds, a running one does not") {
    RadarSnapshot landed = flying(0);
    landed.flight_running = false;
    landed.flight_seconds = 42 * 60 + 37;
    const Glass canvas = radar(landed);
    CHECK(reads_in(canvas, "0:42", 0, 176, 60, 198, 2));
    CHECK(reads_in(canvas, "37", 45, 183, 80, 198));

    RadarSnapshot airborne_again = landed;
    airborne_again.flight_running = true;
    CHECK_FALSE(reads_in(radar(airborne_again), "37", 0, 170, 80, 199));

    RadarSnapshot never_flown;
    CHECK_FALSE(reads_in(radar(never_flown), "00", 0, 170, 80, 199));
}

TEST_CASE("radar page: the seconds take no more ring than they cover") {
    RadarSnapshot landed = flying(0);
    landed.flight_running = false;
    landed.flight_seconds = 42 * 60 + 37;
    const Glass canvas = radar(landed);
    const Glass no_seconds = radar(flying(0));

    CHECK(ink_in(canvas, 52, 170, 72, 186) > 0);
    for (int y = 170; y < 186; y++)
        for (int x = 52; x < 72; x++) CHECK(canvas.get_pixel(x, y) == no_seconds.get_pixel(x, y));
}

TEST_CASE("radar page: the range labels the ring, centred on it and cleared off it") {
    const Glass canvas = radar(flying(0));
    CHECK(reads_in(canvas, "4", 70, 176, 100, 198, 2));
    CHECK(reads_in(canvas, "NM", 95, 183, 130, 198));

    RadarSnapshot wider = flying(0);
    wider.range_step = 3;
    CHECK(reads_in(radar(wider), "8", 70, 176, 100, 198, 2));

    for (int y = 186; y < 196; y++)
        for (int x = 84; x < 88; x++) CHECK_FALSE(canvas.get_pixel(x, y));
}

TEST_CASE("radar page: the ring is labelled and sized in the unit a pilot set") {
    RadarSnapshot metric = flying(0);
    metric.units = skyblip::go::Units::Metric;
    const Glass metric_glass = radar(metric);

    CHECK(reads_in(metric_glass, "8", 70, 176, 100, 198, 2));
    CHECK(reads_in(metric_glass, "KM", 95, 183, 140, 198));
    CHECK_FALSE(reads_in(metric_glass, "NM", 60, 176, 140, 198));

    CHECK(range_metres(metric.range_step, metric.units) == 8000);
    CHECK(range_metres(metric.range_step, skyblip::go::Units::Nautical) == 4 * 1852);
}

TEST_CASE(
    "radar page: the footer counts traffic it is handed, placed or not, either side of the clock" *
    doctest::test_suite("main")) {
    RadarTarget targets[3] = {
        {2000, 0, 0, Level::Advisory},
        {0, -3000, 0, Level::Advisory},
        {40000, 0, 0, Level::Advisory},
    };
    RadarSnapshot snapshot = flying(0);
    snapshot.target_count = 3;
    snapshot.targets = targets;
    snapshot.heard_count = 4;
    const Glass canvas = radar(snapshot);

    CHECK(reads_in(canvas, "FLIGHT", 0, 168, 50, 182));
    CHECK(reads_in(canvas, "0:42", 0, 176, 60, 198, 2));
    CHECK(reads_in(canvas, "4", 170, 170, 200, 200, 3));
    CHECK(reads_in(canvas, "TRAFFIC", 120, 175, 190, 200));

    RadarSnapshot closer = flying(0);
    closer.range_step = 1;
    const Glass near = radar(closer);
    CHECK(reads_in(near, "0", 170, 170, 200, 200, 3));
}

TEST_CASE("radar page: with nothing to fill the table the count dashes, and a fix plays no part") {
    RadarSnapshot deaf = flying(0);
    deaf.receiver_listening = false;
    const Glass canvas = radar(deaf);

    CHECK(reads_in(canvas, "-", 170, 170, 200, 200, 3));
    CHECK_FALSE(reads_in(canvas, "0", 170, 170, 200, 200, 3));
    CHECK(reads_in(canvas, "TRAFFIC", 120, 175, 190, 200));

    RadarSnapshot relayed = deaf;
    relayed.bravo = skyblip::comms::BravoState::Live;
    CHECK(reads_in(radar(relayed), "0", 170, 170, 200, 200, 3));

    RadarSnapshot no_position = flying(0);
    no_position.fix_valid = false;
    CHECK(reads_in(radar(no_position), "0", 170, 170, 200, 200, 3));

    CHECK(reads_in(radar(flying(0)), "0", 170, 170, 200, 200, 3));
}

TEST_CASE("radar page: the count says TRAFFIC for one digit, and TFC for two on both plots") {
    RadarSnapshot one_digit = flying(0);
    one_digit.heard_count = 4;
    CHECK(reads_in(radar(one_digit), "TRAFFIC", 120, 175, 190, 200));

    RadarSnapshot two_digits = flying(0);
    two_digits.heard_count = 12;
    const Glass to_scale = radar(two_digits);
    CHECK(reads_in(to_scale, "TFC", 120, 175, 190, 200));
    CHECK_FALSE(reads_in(to_scale, "TRAFFIC", 0, 0, 200, 200));

    two_digits.plot = RadarPlot::All;
    const Glass all = radar(two_digits);
    CHECK(reads_in(all, "TFC", 120, 175, 190, 200));
    CHECK_FALSE(reads_in(all, "TRAFFIC", 0, 0, 200, 200));
}

TEST_CASE("radar page: the footer sits on one baseline, a margin clear of the glass edge") {
    const Glass canvas = radar(flying(0));
    int clock_bottom = -1, range_bottom = -1, count_bottom = -1;
    for (int y = 180; y < 200; y++)
        for (int x = 0; x < 200; x++)
            if (canvas.get_pixel(x, y)) {
                if (x < 60) clock_bottom = y;
                if (x > 80 && x < 120) range_bottom = y;
                if (x > 170) count_bottom = y;
            }
    CHECK(clock_bottom == count_bottom);
    CHECK(range_bottom == count_bottom);
    for (int y = count_bottom + 1; y < 200; y++)
        for (int x = 0; x < 200; x++) CHECK_FALSE(canvas.get_pixel(x, y));
    CHECK(199 - count_bottom >= 4);
}

TEST_CASE("radar page: anything but a flight is said in the ring, and a flight over the clock") {
    RadarSnapshot searching;
    searching.flight_running = true;
    const Glass no_fix = radar(searching);
    CHECK(reads_in(no_fix, "NO FIX", 40, 120, 160, 160, 2));
    CHECK_FALSE(reads_in(no_fix, "NO FIX", 0, 160, 60, 199));
    CHECK_FALSE(reads_in(no_fix, "FLIGHT", 0, 160, 60, 199));

    RadarSnapshot parked = flying(0);
    parked.flight_running = false;
    const Glass ground = radar(parked);
    CHECK(reads_in(ground, "GROUND", 40, 120, 160, 160, 2));
    CHECK_FALSE(reads_in(ground, "GROUND", 0, 160, 60, 199));

    RadarSnapshot rolling = parked;
    rolling.taxiing = true;
    const Glass taxi = radar(rolling);
    CHECK(reads_in(taxi, "TAXI", 40, 120, 160, 160, 2));
    CHECK_FALSE(reads_in(taxi, "GROUND", 0, 0, 200, 199, 2));

    const Glass airborne = radar(flying(0));
    CHECK(reads_in(airborne, "FLIGHT", 0, 168, 50, 182));
    CHECK_FALSE(reads_in(airborne, "FLIGHT", 20, 20, 180, 160, 2));
}

TEST_CASE("radar page: a warned cell takes the ring, at the size the ring is read at") {
    RadarSnapshot low = flying(47);
    low.battery_low = true;
    low.battery_percent = 4;
    const Glass warned = radar(low);
    CHECK(reads_in(warned, "BAT 4%", 40, 120, 160, 160, 2));
    CHECK(reads_in(warned, "0:42", 0, 176, 60, 198, 2));
    CHECK(reads_in(warned, "FLIGHT", 0, 168, 50, 182));

    RadarSnapshot parked = low;
    parked.flight_running = false;
    const Glass ground = radar(parked);
    CHECK(reads_in(ground, "BAT 4%", 40, 120, 160, 160, 2));
    CHECK(reads_in(ground, "GROUND", 40, 140, 160, 170));
    CHECK_FALSE(reads_in(ground, "GROUND", 40, 120, 160, 160, 2));

    RadarSnapshot rolling = parked;
    rolling.taxiing = true;
    CHECK(reads_in(radar(rolling), "TAXI", 40, 140, 160, 170));

    RadarSnapshot blind = low;
    blind.fix_valid = false;
    blind.stage = skyblip::gnss::Stage::Blind;
    const Glass searching = radar(blind);
    CHECK(reads_in(searching, "BAT 4%", 40, 120, 160, 160, 2));
    CHECK(reads_in(searching, "NO FIX", 40, 140, 160, 170));
    CHECK_FALSE(reads_in(searching, "NO SIGNAL", 0, 0, 200, 199));

    CHECK_FALSE(reads_in(radar(flying(47)), "BAT", 0, 0, 200, 199, 2));

    RadarSnapshot cabled = blind;
    cabled.battery_low = false;
    const Glass charging = radar(cabled);
    CHECK_FALSE(reads_in(charging, "BAT", 0, 0, 200, 199, 2));
    CHECK(reads_in(charging, "NO FIX", 40, 120, 160, 160, 2));
    CHECK(reads_in(charging, "NO SIGNAL", 40, 140, 160, 170));
}

TEST_CASE("radar page: under NO FIX stands how far the receiver has got" *
          doctest::test_suite("main")) {
    RadarSnapshot searching;
    searching.stage = skyblip::gnss::Stage::Blind;
    const Glass looking = radar(searching);
    CHECK(reads_in(looking, "NO FIX", 40, 120, 160, 160, 2));
    CHECK(reads_in(looking, "NO SIGNAL", 40, 140, 160, 170));

    RadarSnapshot reading = searching;
    reading.stage = skyblip::gnss::Stage::Solving;
    const Glass solving = radar(reading);
    CHECK(reads_in(solving, "NO FIX", 40, 120, 160, 160, 2));
    CHECK_FALSE(reads_in(solving, "NO FIX", 40, 140, 160, 170));

    RadarSnapshot quiet = searching;
    quiet.stage = skyblip::gnss::Stage::Silent;
    CHECK(reads_in(radar(quiet), "GPS OFF", 40, 140, 160, 170));

    RadarSnapshot fixed = flying(0);
    fixed.stage = skyblip::gnss::Stage::Fixed;
    const Glass plotted = radar(fixed);
    CHECK_FALSE(reads_in(plotted, "FIX", 0, 0, 200, 199));
    CHECK_FALSE(reads_in(plotted, "NO SIGNAL", 0, 0, 200, 199));
}

TEST_CASE("radar page: a blip on the state word is drawn over it, and the word still reads") {
    RadarTarget behind[1] = {{-4428, 0, 0, Level::None}};
    RadarSnapshot parked = flying(0);
    parked.flight_running = false;
    parked.target_count = 1;
    parked.targets = behind;
    const Glass canvas = radar(parked);

    CHECK(reads_in(canvas, "GROUND", 40, 120, 160, 160, 2));
    CHECK(canvas.get_pixel(93, 154));
    CHECK(canvas.get_pixel(107, 154));
    CHECK(canvas.get_pixel(100, 147));
    CHECK(canvas.get_pixel(100, 161));
}

TEST_CASE("radar page: a cable countdown takes the ring as two lines, OFF IN over the minutes" *
          doctest::test_suite("main")) {
    RadarSnapshot parked = flying(0);
    parked.flight_running = false;
    parked.off_in_min = 4;
    const Glass going = radar(parked);
    CHECK(reads_in(going, "OFF IN", 40, 110, 160, 160, 2));
    CHECK(reads_in(going, "4 MIN", 40, 130, 160, 180, 2));
    CHECK_FALSE(reads_in(going, "GROUND", 0, 0, 200, 199, 2));

    const int top = banner_top(going, "OFF IN");
    CHECK(reads_in(going, "4 MIN", 40, top + line_pitch(2), 160,
                   top + line_pitch(2) + kBannerHeight, 2));

    parked.battery_low = true;
    parked.battery_percent = 4;
    CHECK(reads_in(radar(parked), "OFF IN", 40, 110, 160, 160, 2));
    CHECK_FALSE(reads_in(radar(parked), "BAT 4%", 0, 0, 200, 199, 2));

    parked.plot = RadarPlot::ToScale;
    CHECK(reads_in(radar(parked), "4 MIN", 40, 130, 160, 180, 2));
}

TEST_CASE("radar page: the banner stands on the same rows alone, over a small line, or split" *
          doctest::test_suite("main")) {
    for (const RadarPlot plot : {RadarPlot::All, RadarPlot::ToScale}) {
        RadarSnapshot parked = flying(0);
        parked.flight_running = false;
        parked.plot = plot;
        const int alone = banner_top(radar(parked), "GROUND");
        REQUIRE(alone > 0);

        RadarSnapshot low = parked;
        low.battery_low = true;
        low.battery_percent = 4;
        CHECK(banner_top(radar(low), "BAT 4%") == alone);

        RadarSnapshot going = parked;
        going.off_in_min = 4;
        CHECK(banner_top(radar(going), "OFF IN") == alone);

        RadarSnapshot blind;
        blind.plot = plot;
        blind.stage = skyblip::gnss::Stage::Blind;
        CHECK(banner_top(radar(blind), "NO FIX") == alone);
    }
}

TEST_CASE("radar page: stationary on the ground marks N E S W on the ring, turning with the track" *
          doctest::test_suite("main")) {
    for (const RadarPlot plot : {RadarPlot::All, RadarPlot::ToScale}) {
        RadarSnapshot parked = flying(42);
        parked.flight_running = false;
        parked.plot = plot;
        const Glass angled = radar(parked);
        CHECK(reads_in(angled, "N", 0, 0, 100, 100, 2));
        CHECK(reads_in(angled, "E", 100, 0, 200, 100, 2));
        CHECK(reads_in(angled, "S", 100, 100, 200, 190, 2));
        CHECK(reads_in(angled, "W", 0, 100, 100, 190, 2));
    }

    RadarSnapshot north = flying(0);
    north.flight_running = false;
    north.plot = RadarPlot::All;
    const Glass facing_north = radar(north);
    CHECK(reads_in(facing_north, "N", 88, 12, 112, 36, 2));
    CHECK(reads_in(facing_north, "E", 164, 88, 186, 112, 2));
    CHECK(reads_in(facing_north, "W", 14, 88, 36, 112, 2));
    CHECK_FALSE(reads_in(facing_north, "S", 80, 160, 120, 190, 2));
    CHECK(reads_in(facing_north, "4", 80, 160, 120, 190, 2));
    CHECK_FALSE(facing_north.get_pixel(91, 24));
    CHECK_FALSE(facing_north.get_pixel(108, 24));

    RadarSnapshot east = north;
    east.track_cdeg = 9000;
    const Glass facing_east = radar(east);
    CHECK(reads_in(facing_east, "E", 88, 12, 112, 36, 2));
    CHECK(reads_in(facing_east, "N", 14, 88, 36, 112, 2));
    CHECK(reads_in(facing_east, "S", 164, 88, 186, 112, 2));
    CHECK_FALSE(reads_in(facing_east, "W", 80, 160, 120, 190, 2));
}

TEST_CASE("radar page: cardinals leave the ring on taxi, in flight, and without a fix") {
    RadarSnapshot parked = flying(42);
    parked.flight_running = false;
    parked.plot = RadarPlot::All;
    CHECK(reads_in(radar(parked), "N", 0, 0, 100, 100, 2));

    RadarSnapshot rolling = parked;
    rolling.taxiing = true;
    const Glass taxi = radar(rolling);
    CHECK_FALSE(reads_in(taxi, "N", 0, 0, 100, 100, 2));
    CHECK_FALSE(reads_in(taxi, "E", 100, 0, 200, 100, 2));
    CHECK_FALSE(reads_in(taxi, "S", 100, 100, 200, 180, 2));
    CHECK_FALSE(reads_in(taxi, "W", 0, 100, 100, 180, 2));

    RadarSnapshot airborne = parked;
    airborne.flight_running = true;
    const Glass flight = radar(airborne);
    CHECK_FALSE(reads_in(flight, "N", 0, 0, 100, 100, 2));
    CHECK_FALSE(reads_in(flight, "E", 100, 0, 200, 100, 2));

    RadarSnapshot blind = parked;
    blind.fix_valid = false;
    const Glass no_fix = radar(blind);
    CHECK_FALSE(reads_in(no_fix, "N", 0, 0, 100, 100, 2));
    CHECK_FALSE(reads_in(no_fix, "E", 100, 0, 200, 100, 2));

    RadarSnapshot on_bravo = parked;
    on_bravo.bravo_fix = true;
    const Glass bravo_only = radar(on_bravo);
    CHECK(reads_in(bravo_only, "N", 0, 0, 100, 100, 2));
    CHECK(reads_in(bravo_only, "E", 100, 0, 200, 100, 2));
}

TEST_CASE("radar page: a cardinal drops out under corner marks or traffic") {
    RadarSnapshot no_tx = flying(30);
    no_tx.flight_running = false;
    no_tx.plot = RadarPlot::ToScale;
    no_tx.no_tx = skyblip::timing::NoTx::Pps;
    const Glass cornered = radar(no_tx);
    CHECK_FALSE(reads_in(cornered, "N", 0, 0, 100, 100, 2));
    CHECK(reads_in(cornered, "E", 140, 0, 200, 100, 2));
    CHECK(reads_in(cornered, "W", 0, 100, 80, 190, 2));

    RadarTarget targets[2] = {
        {0, 4 * kMetresPerNm, 0, Level::None},
        {6 * kMetresPerNm, 0, 120, Level::None},
    };
    RadarSnapshot parked = flying(0);
    parked.flight_running = false;
    parked.plot = RadarPlot::All;
    parked.target_count = 2;
    parked.targets = targets;
    const Glass overlapped = radar(parked);
    CHECK_FALSE(reads_in(overlapped, "E", 160, 85, 190, 115, 2));
    CHECK_FALSE(reads_in(overlapped, "N", 85, 10, 115, 40, 2));
    CHECK(reads_in(overlapped, "W", 14, 88, 36, 112, 2));
    CHECK_FALSE(overlapped.get_pixel(176, 100));
    CHECK(overlapped.get_pixel(176 - 7, 100));
    CHECK(overlapped.get_pixel(176 + 7, 100));
    CHECK(overlapped.get_pixel(176, 100 - 7));
    CHECK(overlapped.get_pixel(176, 100 + 7));
}
