#include "core/comms/peer.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/bravo_corner.h"
#include "products/skyblip_go/pages/bravo_log.h"
#include "products/skyblip_go/pages/gmeter.h"
#include "products/skyblip_go/pages/radio_log.h"
#include "products/skyblip_go/pages/rf_check.h"
#include "products/skyblip_go/pages/satellites.h"
#include "products/skyblip_go/pages/self_test.h"
#include "products/skyblip_go/pages/sixpack.h"
#include "products/skyblip_go/pages/status.h"
#include "test/support/bravo_flight.h"
#include "test/support/glass_text.h"
#include "test/support/radar_rig.h"

using namespace skyblip;

namespace {

const ui::Canvas& on(Flight& flight, go::Page page) {
    flight.go().show(page);
    flight.go().run(flight.tango.now_ms, flight.tango.now_ms + 1100);
    flight.tango.now_ms += 1100;
    REQUIRE(flight.go().product.screen().page() == page);
    return flight.glass();
}

bool top_line_reads(const ui::Canvas& glass, const char* text, bool ink = true) {
    return reads_in(glass, text, go::kGlassWidth / 2, 0, go::kGlassWidth, go::kOneLineMarkEndY, 1,
                    ink);
}

void lose_the_link(Flight& flight) {
    flight.fly(3);
    flight.tango.air.set_in_range(false);
    flight.tango.air.drop();
    flight.fly(6);
    REQUIRE(flight.state().bravo == comms::BravoState::LinkDown);
}

}

TEST_CASE("bravo corner glass: a lost Bravo says B and why, solid, on every page NO TX marks") {
    for (const go::Page page : {go::Page::GMeter, go::Page::Status, go::Page::RfCheck,
                                go::Page::Satellites, go::Page::RadioLog, go::Page::SelfTest}) {
        CAPTURE(static_cast<int>(page));
        Flight flight;
        lose_the_link(flight);
        const ui::Canvas& glass = on(flight, page);
        CHECK(go::corner_reads(glass, "B", true));
        CHECK(go::corner_reads(glass, "NO LINK", false));
    }
}

TEST_CASE("bravo corner glass: nearby and BRAVO LOG say the corner's word in their own row") {
    Flight flight;
    lose_the_link(flight);
    CHECK_FALSE(go::corner_reads(on(flight, go::Page::Nearby), "NO LINK", false));
    CHECK_FALSE(go::corner_reads(on(flight, go::Page::BravoLog), "NO LINK", false));
    CHECK(reads_in(flight.glass(), "NO LINK", 100, 0, go::kGlassWidth, 12));
}

TEST_CASE(
    "bravo corner glass: a Bravo whose link the Go refused says UPDATE, not NO LINK, wherever "
    "Bravo is named") {
    Flight flight;
    flight.fly(3);
    flight.tango.bravo.health.protocol_version = BravoStub::kProtocolVersion + 1;
    flight.fly(6);
    const ui::Canvas& status = on(flight, go::Page::Status);
    CHECK(go::corner_reads(status, "UPDATE", false));
    CHECK_FALSE(go::corner_reads(status, "NO LINK", false));
    CHECK(top_line_reads(on(flight, go::Page::SixPack), "UPDATE", false));
    CHECK(go::corner_reads(on(flight, go::Page::Radar), "UPDATE", false));
    CHECK(reads_in(on(flight, go::Page::Nearby), "UPDATE", 0, 0, go::kGlassWidth, 40, 2));
    CHECK(reads_in(on(flight, go::Page::BravoLog), "UPDATE", 100, 0, go::kGlassWidth, 12));
}

TEST_CASE("bravo corner glass: the BRAVO page says the corner's reason in place of CONNECTED") {
    Flight flight;
    flight.fly(3);
    CHECK(reads_in(on(flight, go::Page::Bravo), "CONNECTED", 0, 0, go::kGlassWidth,
                   go::kGlassHeight, 2));
    flight.tango.bravo.health.status_fields =
        "\"battery_percent\":9,\"charging\":false,\"power_level\":\"low\"";
    flight.fly(2);
    CHECK(reads_in(on(flight, go::Page::Bravo), "BAT 9%", 0, 0, go::kGlassWidth, go::kGlassHeight,
                   2));
}

TEST_CASE("bravo corner glass: a live Bravo leaves the corner empty, and a low cell says so") {
    Flight flight;
    flight.fly(3);
    CHECK_FALSE(go::corner_reads(on(flight, go::Page::Status), "B"));
    flight.tango.bravo.health.status_fields =
        "\"battery_percent\":9,\"charging\":false,\"power_level\":\"low\"";
    flight.fly(2);
    const ui::Canvas& glass = on(flight, go::Page::Status);
    CHECK(go::corner_reads(glass, "B"));
    CHECK(go::corner_reads(glass, "BAT 9%"));
}

TEST_CASE("bravo corner glass: the badge stands flush with NO TX's margin at 11 px tall") {
    go::Glass canvas;
    canvas.clear(true);
    const go::CornerPatch patch =
        go::draw_bravo_corner(canvas, {comms::BravoState::LinkDown, false, std::nullopt});
    CHECK(patch.height == go::kBravoBadgeHeight);
    CHECK(patch.x + patch.width == go::kBravoBadgeRight);
    CHECK(
        reads_at(canvas, patch.x + go::kBravoBadgeReasonOffset, patch.y + 2, "NO LINK", 1, false));
    CHECK(reads_at(canvas, patch.x + 2, patch.y + 2, "B", 1, true));
    CHECK(canvas.get_pixel(patch.x + patch.width - 1, patch.y));
    CHECK_FALSE(canvas.get_pixel(patch.x + patch.width, patch.y));
}

TEST_CASE(
    "bravo corner glass: on the six-pack a lost Bravo says B and why on one line, solid, in "
    "place of ALT FT" *
    doctest::test_suite("main")) {
    Flight flight;
    lose_the_link(flight);
    const ui::Canvas& glass = on(flight, go::Page::SixPack);
    CHECK(top_line_reads(glass, "NO LINK", false));
    CHECK(top_line_reads(glass, "B", true));
    CHECK_FALSE(reads_in(glass, "ALT", 0, 0, go::kGlassWidth, go::kOneLineMarkEndY));
}

TEST_CASE("bravo corner glass: on the six-pack a low cell reads B and BAT with its level") {
    Flight flight;
    flight.fly(3);
    flight.tango.bravo.health.status_fields =
        "\"battery_percent\":9,\"charging\":false,\"power_level\":\"low\"";
    flight.fly(2);
    const ui::Canvas& glass = on(flight, go::Page::SixPack);
    CHECK(top_line_reads(glass, "B"));
    CHECK(top_line_reads(glass, "BAT 9%"));
}

TEST_CASE(
    "bravo corner glass: on the six-pack no mark covers what the page draws, whatever it says") {
    for (const go::Units units : {go::Units::Nautical, go::Units::Metric}) {
        for (int reason = 0; reason <= static_cast<int>(timing::NoTx::Held); reason++) {
            for (int state = 0; state <= static_cast<int>(comms::BravoState::Untimed); state++) {
                for (const bool cell_low : {false, true}) {
                    CAPTURE(reason);
                    CAPTURE(state);
                    CAPTURE(cell_low);
                    const go::BravoCorner corner{static_cast<comms::BravoState>(state), cell_low,
                                                 100};
                    go::SixPackSnapshot snapshot;
                    snapshot.fix_valid = true;
                    snapshot.units = units;
                    snapshot.marks[0] =
                        go::no_tx_patch(static_cast<timing::NoTx>(reason), go::MarkLines::OneLine);
                    snapshot.marks[1] = go::bravo_corner_patch(corner, go::MarkLines::OneLine);
                    go::Glass page;
                    go::draw_sixpack(page, snapshot);
                    const go::CornerPatch& right = snapshot.marks[1];
                    CHECK_FALSE(go::overlaps(snapshot.marks[0], right.x, right.y, right.width,
                                             right.height));
                    int covered = 0;
                    for (const go::CornerPatch& mark : snapshot.marks)
                        for (int y = mark.y; y < mark.y + mark.height; y++)
                            for (int x = mark.x; x < mark.x + mark.width; x++)
                                covered += page.get_pixel(x, y) ? 1 : 0;
                    CHECK(covered == 0);
                }
            }
        }
    }
}

TEST_CASE("bravo corner glass: a Bravo not lost is framed, so it never reads as a title") {
    for (const go::MarkLines lines : {go::MarkLines::OneLine, go::MarkLines::TightOneLine}) {
        const go::BravoCorner corner{comms::BravoState::CellLow, true, 9};
        go::Glass canvas;
        canvas.clear(true);
        go::draw_bravo_corner(canvas, corner, lines);
        const go::CornerPatch patch = go::bravo_corner_patch(corner, lines);
        const int right = patch.x + patch.width - 1, bottom = patch.y + patch.height - 1;
        CHECK(canvas.get_pixel(patch.x, patch.y));
        CHECK(canvas.get_pixel(right, bottom));
        CHECK(canvas.get_pixel(patch.x, bottom));
        CHECK_FALSE(canvas.get_pixel(patch.x + 1, patch.y + 1));
    }
}

TEST_CASE("bravo corner glass: both marks in one line leave every row from kOneLineMarkEndY") {
    go::Glass canvas;
    canvas.clear(true);
    go::draw_no_tx(canvas, timing::NoTx::Pps, go::MarkLines::OneLine);
    go::draw_bravo_corner(canvas, {comms::BravoState::LinkDown, true, 9}, go::MarkLines::OneLine);
    CHECK(reads_at(canvas, go::kNoTxMargin, go::kNoTxMargin, "NO TX", 1, false));
    CHECK(top_line_reads(canvas, "NO LINK", false));
    bool untouched = true;
    for (int y = go::kOneLineMarkEndY; y < go::kGlassHeight; y++)
        for (int x = 0; x < go::kGlassWidth; x++) untouched = untouched && !canvas.get_pixel(x, y);
    CHECK(untouched);
}

TEST_CASE("bravo corner glass: NO TX and [B] NO LINK cover zero pixels on every titled page") {
    const go::BravoCorner lost{comms::BravoState::LinkDown, true, 100};
    auto check_clear = [&](const go::Glass& page, const go::CornerPatch& left,
                           const go::CornerPatch& right) {
        CHECK_FALSE(go::overlaps(left, right.x, right.y, right.width, right.height));
        int covered = 0;
        for (const go::CornerPatch& mark : {left, right})
            for (int y = mark.y; y < mark.y + mark.height; y++)
                for (int x = mark.x; x < mark.x + mark.width; x++)
                    covered += page.get_pixel(x, y) ? 1 : 0;
        CHECK(covered == 0);
    };

    const go::CornerPatch tall_left = go::no_tx_patch(timing::NoTx::Address);
    const go::CornerPatch tall_right = go::bravo_corner_patch(lost);
    {
        go::GMeterSnapshot gm;
        gm.inclinometer_fitted = true;
        gm.marks[0] = tall_left;
        gm.marks[1] = tall_right;
        go::Glass page;
        go::draw_gmeter(page, gm);
        check_clear(page, tall_left, tall_right);
        CHECK(reads_in(page, "G METER", 40, 0, 150, 21, 2));
    }
    {
        go::StatusSnapshot st;
        st.callsign = "S-BLIP999";
        st.no_tx = timing::NoTx::Address;
        st.marks[0] = tall_left;
        st.marks[1] = tall_right;
        go::Glass page;
        go::draw_status(page, st);
        check_clear(page, tall_left, tall_right);
        CHECK(reads_in(page, "TX OFF ADDRESS", 100, 70, go::kGlassWidth - 3, 86));
    }
    {
        go::SelfTestSnapshot sf;
        sf.marks[0] = tall_left;
        sf.marks[1] = tall_right;
        go::Glass page;
        go::draw_self_test(page, sf);
        check_clear(page, tall_left, tall_right);
        CHECK(reads_in(page, "SELF TEST", 40, 0, 150, 21, 1));
    }

    const go::CornerPatch tight_left =
        go::no_tx_patch(timing::NoTx::Address, go::MarkLines::TightOneLine);
    const go::CornerPatch tight_right = go::bravo_corner_patch(lost, go::MarkLines::TightOneLine);
    {
        go::SatellitesSnapshot sat;
        sat.fix_valid = true;
        sat.satellites = 12;
        sat.marks[0] = tight_left;
        sat.marks[1] = tight_right;
        go::Glass page;
        go::draw_satellites(page, sat);
        check_clear(page, tight_left, tight_right);
        CHECK(reads_in(page, "SATELLITES", 35, 0, 145, 13));
    }
    {
        go::RadioLogSnapshot rl;
        rl.marks[0] = tight_left;
        rl.marks[1] = tight_right;
        go::Glass page;
        go::draw_radio_log(page, rl);
        check_clear(page, tight_left, tight_right);
        CHECK(reads_in(page, "BAND", 120, 12, go::kGlassWidth, 22));
    }
    {
        go::RfCheckSnapshot rf;
        rf.marks[0] = tight_left;
        rf.marks[1] = tight_right;
        go::Glass page;
        go::draw_rf_check(page, rf);
        check_clear(page, tight_left, tight_right);
        CHECK(reads_in(page, "BAND", 120, 12, go::kGlassWidth, 22));
    }
    {
        go::BravoLogSnapshot bl;
        bl.state = comms::BravoState::LinkDown;
        bl.tag = 0x1A2B;
        bl.no_tx_mark = tight_left;
        go::Glass page;
        go::draw_bravo_log(page, bl);
        check_clear(page, tight_left, go::CornerPatch{});
    }
}
