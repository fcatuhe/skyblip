#include "core/comms/peer.h"
#include "core/gnss/acquisition.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/radar.h"
#include "test/support/glass_text.h"
#include "test/support/radar_rig.h"

using namespace skyblip::go;
using skyblip::reads_in;
using skyblip::comms::BravoState;

TEST_CASE("radar page: a live Bravo is a B by the traffic count, and the corner stays empty") {
    for (const RadarPlot plot : {RadarPlot::ToScale, RadarPlot::All}) {
        RadarSnapshot live = flying(0);
        live.plot = plot;
        live.bravo = BravoState::Live;
        const Glass canvas = radar(live);
        CHECK(marks_bravo_live(canvas));
        CHECK_FALSE(corner_reads(canvas, "B"));
        CHECK_FALSE(reads_in(canvas, "BRAVO", 0, 0, 200, 200));
    }

    RadarSnapshot unpaired = flying(0);
    CHECK_FALSE(marks_bravo_live(radar(unpaired)));
    CHECK_FALSE(reads_in(radar(unpaired), "BRAVO", 0, 0, 200, 200));
}

TEST_CASE("radar page: a live Bravo's B stands fixed over the traffic digits on every mode") {
    struct Case {
        RadarPlot plot;
        int heard;
        const char* word;
    };
    for (const Case each :
         {Case{RadarPlot::ToScale, 3, "TRAFFIC"}, Case{RadarPlot::ToScale, 12, "TFC"},
          Case{RadarPlot::All, 3, "TRAFFIC"}, Case{RadarPlot::All, 12, "TFC"}}) {
        CAPTURE(each.heard);
        CAPTURE(each.word);
        RadarSnapshot unpaired = flying(0);
        unpaired.plot = each.plot;
        unpaired.heard_count = each.heard;
        RadarSnapshot live = unpaired;
        live.bravo = BravoState::Live;
        const Glass bare = radar(unpaired), marked = radar(live);

        const int digits_x = each.heard > 9 ? 163 : 181;
        const int footer_y = 189;
        CHECK(reads_in(marked, each.word, 100, footer_y, digits_x, kGlassHeight));
        CHECK(marks_bravo_live(marked));

        int left = kGlassWidth, top = kGlassHeight, right = -1, bottom = -1;
        for (int y = 0; y < kGlassHeight; y++)
            for (int x = 0; x < kGlassWidth; x++)
                if (bare.get_pixel(x, y) != marked.get_pixel(x, y)) {
                    left = x < left ? x : left;
                    right = x > right ? x : right;
                    top = y < top ? y : top;
                    bottom = y > bottom ? y : bottom;
                }
        CHECK(left == 185);
        CHECK(top == 160);
        CHECK(right - left + 1 == 11);
        CHECK(bottom - top + 1 == 13);
        int under = 0;
        for (int y = top - 1; y <= bottom + 1; y++)
            for (int x = left - 1; x <= right + 1; x++) under += bare.get_pixel(x, y) ? 1 : 0;
        CHECK(under == 0);
    }
}

TEST_CASE(
    "radar page: a Bravo that brings no traffic says B and why in the corner, solid when lost" *
    doctest::test_suite("main")) {
    struct Case {
        BravoState state;
        const char* why;
        bool lost;
    };
    for (const Case each :
         {Case{BravoState::Waiting, "NO LINK", false},
          Case{BravoState::WaitingUtc, "NO SIGNAL", false},
          Case{BravoState::WaitingGpsOff, "GPS OFF", false},
          Case{BravoState::FindsFix, "NO FIX", false}, Case{BravoState::LinkDown, "NO LINK", true},
          Case{BravoState::NoUtc, "NO SIGNAL", true}, Case{BravoState::GpsOff, "GPS OFF", true},
          Case{BravoState::ReceiverDown, "RX DOWN", true}}) {
        CAPTURE(each.why);
        CAPTURE(each.lost);
        for (const RadarPlot plot : {RadarPlot::ToScale, RadarPlot::All}) {
            RadarSnapshot snapshot = flying(0);
            snapshot.plot = plot;
            snapshot.bravo = each.state;
            const Glass canvas = radar(snapshot);
            CHECK(corner_reads(canvas, "B", true));
            CHECK(corner_reads(canvas, each.why, !each.lost));
            CHECK_FALSE(corner_reads(canvas, each.why, each.lost));
            CHECK_FALSE(marks_bravo_live(canvas));
        }
    }
}

TEST_CASE("radar page: the ring speaks for the Go alone, whatever Bravo says") {
    RadarSnapshot parked = flying(0);
    parked.flight_running = false;
    parked.bravo = BravoState::LinkDown;
    const Glass ground = radar(parked);
    CHECK(reads_in(ground, "GROUND", 20, 110, 180, 165, 2));
    CHECK_FALSE(reads_in(ground, "BRAVO", 0, 30, 200, 200, 2));

    RadarSnapshot blind = parked;
    blind.fix_valid = false;
    blind.stage = skyblip::gnss::Stage::Blind;
    blind.bravo = BravoState::Waiting;
    const Glass searching = radar(blind);
    CHECK(reads_in(searching, "NO SIGNAL", 20, 120, 180, 160, 2));
    CHECK_FALSE(reads_in(searching, "NO FIX", 0, 0, 200, 199));
    CHECK(corner_reads(searching, "NO LINK"));
}

TEST_CASE("radar page: a plot on Bravo's fix reads Go's stage over BRAVO GPS, never GROUND") {
    RadarSnapshot parked = flying(0);
    parked.flight_running = false;
    parked.bravo_fix = true;
    parked.stage = skyblip::gnss::Stage::Silent;
    parked.bravo = BravoState::Live;
    const Glass on_bravo = radar(parked);
    CHECK(reads_in(on_bravo, "GPS OFF", 20, 120, 180, 160, 2));
    CHECK(reads_in(on_bravo, "BRAVO GPS", 20, 140, 180, 175));
    CHECK_FALSE(reads_in(on_bravo, "GROUND", 20, 110, 180, 165, 2));
    CHECK_FALSE(reads_in(on_bravo, "NO FIX", 20, 110, 180, 175, 2));
}

TEST_CASE(
    "radar page: a live Bravo on a low cell adds a black cell tab left of its fixed B, and "
    "Untimed keeps BAT top-right") {
    for (const RadarPlot plot : {RadarPlot::ToScale, RadarPlot::All}) {
        RadarSnapshot low = flying(0);
        low.plot = plot;
        low.bravo = BravoState::CellLow;
        low.bravo_battery_low = true;
        low.bravo_battery_percent = 9;
        const Glass canvas = radar(low);
        CHECK(marks_bravo_low_cell(canvas));
        CHECK_FALSE(corner_reads(canvas, "BAT 9%"));
    }

    RadarSnapshot untimed = flying(0);
    untimed.bravo = BravoState::Untimed;
    untimed.bravo_battery_low = true;
    untimed.bravo_battery_percent = 9;
    const Glass top_bat = radar(untimed);
    CHECK(corner_reads(top_bat, "B"));
    CHECK(corner_reads(top_bat, "BAT 9%"));
    CHECK_FALSE(marks_bravo_live(top_bat));

    RadarSnapshot both = flying(0);
    both.bravo = BravoState::CellLow;
    both.bravo_battery_low = true;
    both.battery_low = true;
    both.battery_percent = 4;
    const Glass warned = radar(both);
    CHECK(reads_in(warned, "BAT 4%", 40, 120, 160, 160, 2));
    CHECK(marks_bravo_low_cell(warned));
}

TEST_CASE("radar page: a Bravo on a low cell that brings no traffic shows only the fault") {
    RadarSnapshot snapshot = flying(0);
    snapshot.bravo = BravoState::ReceiverDown;
    snapshot.bravo_battery_low = true;
    snapshot.bravo_battery_percent = 9;
    const Glass canvas = radar(snapshot);
    CHECK(corner_reads(canvas, "B", true));
    CHECK(corner_reads(canvas, "RX DOWN", false));
    CHECK_FALSE(corner_reads(canvas, "BAT", false));
    CHECK_FALSE(marks_bravo_live(canvas));
}

TEST_CASE("radar page: traffic over a lost Bravo's corner still shows via knock-out") {
    RadarTarget corner_target[1] = {{7085, 6040, 0, skyblip::traffic::Level::None}};
    RadarSnapshot lost = flying(0);
    lost.bravo = BravoState::LinkDown;
    const Glass empty = radar(lost);
    lost.target_count = 1;
    lost.targets = corner_target;
    const Glass busy = radar(lost);
    int differ = 0;
    for (int y = 2; y < 14; y++)
        for (int x = 141; x < 198; x++)
            if (empty.get_pixel(x, y) != busy.get_pixel(x, y)) differ++;
    CHECK(differ > 10);
}
