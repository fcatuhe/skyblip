#include "core/comms/peer.h"
#include "core/traffic/bearingless.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/radar.h"
#include "products/skyblip_go/pages/radar_bearingless.h"
#include "test/support/glass_text.h"
#include "test/support/radar_rig.h"
#include "ui/widgets/blip.h"

using namespace skyblip;
using namespace skyblip::go;
using skyblip::comms::BravoState;

namespace {

constexpr int kTop = 4;
constexpr int kLetterSide = 11;

RadarSnapshot with_bearingless(const traffic::BearinglessRow* rows, int count, int more = 0,
                               RadarPlot plot = RadarPlot::All) {
    RadarSnapshot snapshot = flying(0);
    snapshot.plot = plot;
    snapshot.bravo = BravoState::Live;
    snapshot.bearingless = rows;
    snapshot.bearingless_count = count;
    snapshot.bearingless_more = more;
    return snapshot;
}

bool blip_drawn(const Glass& canvas, int x, int y, ui::Vertical vertical) {
    Glass alone;
    alone.clear(true);
    ui::draw_blip(alone, x, y, vertical, ui::Trend::Steady, false);
    int inked = 0;
    for (int row = 0; row < kGlassHeight; row++)
        for (int column = 0; column < kGlassWidth; column++) {
            if (!alone.get_pixel(column, row)) continue;
            if (!canvas.get_pixel(column, row)) return false;
            inked++;
        }
    return inked > 0;
}

int first_y(ui::Vertical vertical) { return kTop + ui::blip_above(vertical, ui::Trend::Steady); }

int second_y(ui::Vertical first, ui::Vertical second) {
    return first_y(first) + ui::blip_below(first, ui::Trend::Steady) + kBearinglessGapPx +
           ui::blip_above(second, ui::Trend::Steady);
}

}

TEST_CASE(
    "radar page: a transponder with no bearing is its blip in the corner, a framed S beside") {
    const traffic::BearinglessRow above{0x3C0001, 200, nullptr};
    for (const RadarPlot plot : {RadarPlot::All, RadarPlot::ToScale}) {
        CAPTURE(static_cast<int>(plot));
        const Glass canvas = radar(with_bearingless(&above, 1, 0, plot));
        const int x = bearingless_column_x();
        CHECK(x == kGlassWidth - kTop - ui::blip_beside(ui::Vertical::Above));
        CHECK(blip_drawn(canvas, x, first_y(ui::Vertical::Above), ui::Vertical::Above));
        CHECK(reads_in(canvas, "S", x - 30, 0, x, 20));
    }

    const Glass bare = radar(with_bearingless(&above, 0));
    CHECK_FALSE(corner_reads(bare, "S"));
}

TEST_CASE("radar page: the higher risk stands in the corner and the next one under it") {
    const traffic::BearinglessRow rows[2] = {{0x3C0001, 30, nullptr}, {0x3C0002, -400, nullptr}};
    const Glass canvas = radar(with_bearingless(rows, 2));
    const int x = bearingless_column_x();
    CHECK(blip_drawn(canvas, x, first_y(ui::Vertical::Level), ui::Vertical::Level));
    CHECK(blip_drawn(canvas, x, second_y(ui::Vertical::Level, ui::Vertical::FarBelow),
                     ui::Vertical::FarBelow));
}

TEST_CASE("radar page: the transponders past the two shown are a count under them") {
    const traffic::BearinglessRow rows[2] = {{0x3C0001, 200, nullptr}, {0x3C0002, -200, nullptr}};
    const Glass canvas = radar(with_bearingless(rows, 2, 3));
    const int x = bearingless_column_x();
    const int below = second_y(ui::Vertical::Above, ui::Vertical::Below) +
                      ui::blip_below(ui::Vertical::Below, ui::Trend::Steady);
    CHECK(reads_in(canvas, "+3", x - 10, below, x + 10, below + 20));

    const Glass capped = radar(with_bearingless(rows, 2, 140));
    CHECK(reads_in(capped, "+99", x - 12, below, x + 12, below + 20));
}

TEST_CASE("radar page: Mode S keeps top-right alone while a low-cell Bravo marks beside live B") {
    const traffic::BearinglessRow above{0x3C0001, 200, nullptr};
    RadarSnapshot snapshot = with_bearingless(&above, 1, 0, RadarPlot::ToScale);
    snapshot.bravo = BravoState::CellLow;
    snapshot.bravo_battery_low = true;
    snapshot.bravo_battery_percent = 9;
    const Glass canvas = radar(snapshot);

    const int letter_left = bearingless_column_x() - ui::blip_beside(ui::Vertical::Above) -
                            kBearinglessMarkGapPx - kLetterSide;
    CHECK(reads_in(canvas, "S", letter_left, 0, letter_left + kLetterSide, 20));
    CHECK_FALSE(reads_in(canvas, "BAT", 80, 0, letter_left, 24));
    CHECK(marks_bravo_low_cell(canvas));
}

TEST_CASE("radar page: Mode S clamps S on screen when the first target is below") {
    const traffic::BearinglessRow below{0x3C0001, -200, nullptr};
    const Glass canvas = radar(with_bearingless(&below, 1, 0, RadarPlot::ToScale));
    const int letter_left = bearingless_column_x() - ui::blip_beside(ui::Vertical::Above) -
                            kBearinglessMarkGapPx - kLetterSide;
    CHECK(reads_in(canvas, "S", letter_left, 2, letter_left + kLetterSide, 16));
    CHECK(canvas.get_pixel(letter_left, 2));
}
