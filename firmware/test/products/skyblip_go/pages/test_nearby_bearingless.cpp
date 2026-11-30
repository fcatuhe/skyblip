#include <cstring>

#include "core/model/aircraft.h"
#include "core/traffic/bearingless.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/nearby.h"
#include "test/support/glass_text.h"
#include "test/support/nearby_glass.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

int row_y(int index) { return kNearbyFirstRowY + kNearbyLineHeight + index * kNearbyLineHeight; }

bool reads_right_of(const Glass& canvas, int x_end, int y, const char* text) {
    return reads_at(canvas,
                    x_end - static_cast<int>(std::strlen(text)) * ui::kCellWidth * kNearbyScale, y,
                    text, kNearbyScale);
}

traffic::RangeRow placed(uint32_t address, int32_t ground_m) {
    traffic::RangeRow row;
    row.address = address;
    row.source = model::Source::Adsb;
    row.ground_m = ground_m;
    row.up_m = 100;
    return row;
}

NearbySnapshot paired_with(const traffic::RangeRow* rows, int count,
                           const traffic::BearinglessRow* bearingless, int bearingless_count,
                           int more = 0) {
    NearbySnapshot snapshot;
    snapshot.go.battery_percent = 87;
    snapshot.go.stage = gnss::Stage::Fixed;
    snapshot.go.satellites = 11;
    snapshot.bravo.state = comms::BravoState::Live;
    snapshot.bravo.battery_percent = 64;
    snapshot.bravo.satellites = 9;
    snapshot.fix_valid = true;
    snapshot.rows = rows;
    snapshot.row_count = count;
    snapshot.bearingless = bearingless;
    snapshot.bearingless_count = bearingless_count;
    snapshot.bearingless_more = more;
    return snapshot;
}

bool lists_at(const Glass& canvas, int index, char letter, const char* address) {
    const char source[2] = {letter, 0};
    return reads_at(canvas, kNearbyIdX, row_y(index), source, kNearbyScale) &&
           reads_at(canvas, kNearbyAddressX, row_y(index) + kNearbyAddressDrop, address, 1);
}

}

TEST_CASE("nearby: transponders with no bearing come first, S with no distance and their height") {
    const traffic::BearinglessRow bearingless[2] = {{0x3C4B12, 37, nullptr},
                                                    {0x44A0F3, -213, nullptr}};
    const traffic::RangeRow rows[2] = {placed(0x3FA21C, 2200), placed(0x4C11A0, 3400)};
    Glass canvas;
    draw_nearby(canvas, paired_with(rows, 2, bearingless, 2));

    CHECK(lists_at(canvas, 0, 'S', "3C4B12"));
    CHECK(reads_right_of(canvas, kNearbyDistanceEnd, row_y(0), "--"));
    CHECK(reads_right_of(canvas, kNearbyRelativeAltitudeEnd, row_y(0), "+01"));
    CHECK(lists_at(canvas, 1, 'S', "44A0F3"));
    CHECK(reads_right_of(canvas, kNearbyRelativeAltitudeEnd, row_y(1), "-07"));
    CHECK(lists_at(canvas, 2, 'B', "3FA21C"));
    CHECK(lists_at(canvas, 3, 'B', "4C11A0"));
}

TEST_CASE("nearby: a dotted rule parts the transponders with no bearing from the placed ones") {
    const traffic::BearinglessRow bearingless{0x3C4B12, 37, nullptr};
    const traffic::RangeRow rows[1] = {placed(0x3FA21C, 2200)};
    Glass canvas;
    draw_nearby(canvas, paired_with(rows, 1, &bearingless, 1));

    const int rule_y = row_y(0) + kNearbyBearinglessRuleDrop;
    int inked = 0;
    for (int x = kNearbyIdX; x < kNearbyRelativeAltitudeEnd; x++)
        inked += canvas.get_pixel(x, rule_y) ? 1 : 0;
    CHECK(inked > 40);
    CHECK(inked < kNearbyRelativeAltitudeEnd - kNearbyIdX);
}

TEST_CASE("nearby: past two, the rest are one row, and the placed rows fill what is left") {
    const traffic::BearinglessRow bearingless[2] = {{0x3C4B12, 37, nullptr},
                                                    {0x44A0F3, -213, nullptr}};
    traffic::RangeRow rows[7];
    const char* addresses[7] = {"3D0000", "3D0001", "3D0002", "3D0003",
                                "3D0004", "3D0005", "3D0006"};
    for (int i = 0; i < 7; i++)
        rows[i] = placed(0x3D0000 + static_cast<uint32_t>(i), 1000 + 100 * i);
    Glass canvas;
    draw_nearby(canvas, paired_with(rows, 7, bearingless, 2, 3));

    CHECK(reads_at(canvas, kNearbyAddressX, row_y(2) + kNearbyAddressDrop, "+3 MORE", 1));
    for (int i = 0; i < 4; i++) CHECK(lists_at(canvas, 3 + i, 'B', addresses[i]));
    CHECK_FALSE(nearby_lists(canvas, 'B', addresses[4]));
}

TEST_CASE("nearby: transponders with no bearing alone are traffic, not NO TRAFFIC") {
    const traffic::BearinglessRow bearingless{0x3C4B12, 37, nullptr};
    Glass canvas;
    draw_nearby(canvas, paired_with(nullptr, 0, &bearingless, 1));
    CHECK(lists_at(canvas, 0, 'S', "3C4B12"));
    CHECK_FALSE(reads_in(canvas, "NO TRAFFIC", 0, 0, kGlassWidth, kGlassHeight, kNearbyScale));
}
