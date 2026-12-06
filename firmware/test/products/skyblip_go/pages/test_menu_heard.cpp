#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/aircraft.h"
#include "products/skyblip_go/pages/menu.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/menu_bench.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

Aircraft named(const char* callsign, uint32_t address = kAircraftAddressUnset,
               uint32_t flarm_id = kFlarmIdUnset) {
    Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    aircraft.flarm_id = flarm_id;
    return aircraft;
}

Detected heard(const char* callsign, uint32_t address) {
    Detected detected;
    detected.state = Detection::Heard;
    detected.address = address;
    std::strcpy(detected.callsign, callsign);
    return detected;
}

Glass editor_of(const Bench& bench, MenuRow focus) {
    MenuSnapshot snapshot;
    snapshot.page = Page::Radar;
    snapshot.submenu = Submenu::AircraftEditor;
    snapshot.values = bench.values;
    snapshot.values.aircraft = bench.values.settings.flown();
    snapshot.focus = focus;
    snapshot.focus_index = menu_row_index(snapshot_menu(snapshot), focus);
    Glass canvas;
    draw_menu(canvas, snapshot);
    return canvas;
}

std::string value_of(MenuRow row, const MenuValues& values) {
    char out[kMenuValueBytes];
    menu_row_value(out, row, values);
    return out;
}

}

TEST_CASE("aircraft editor: what Bravo hears never renames the aircraft, it is added instead" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.values.settings.flown() = named("D-EABC", 0x3C6586);
    bench.values.detected = heard("D-EFLY", 0x3C4A21);
    bench.focus_on(MenuRow::Detected);
    CHECK(reads_button_key(editor_of(bench, MenuRow::Detected), "ADD"));

    CHECK(bench.change() == MenuAction::Use);
    CHECK_FALSE(bench.editor.active());
    CHECK(bench.values.settings.aircraft_count == 2);
    CHECK(std::string(bench.values.settings.aircraft[0].callsign) == "D-EABC");
    CHECK(bench.values.settings.aircraft[0].aircraft_address == 0x3C6586u);
    CHECK(std::string(bench.values.settings.flown().callsign) == "D-EFLY");
    CHECK(bench.values.settings.flown().aircraft_address == 0x3C4A21u);
}

TEST_CASE("aircraft editor: what Bravo hears fills an aircraft with no address and no other name") {
    Bench bench;
    bench.values.settings.flown() = named("D-EFLY");
    bench.values.detected = heard("D-EFLY", 0x3C4A21);
    bench.focus_on(MenuRow::Detected);
    CHECK(reads_button_key(editor_of(bench, MenuRow::Detected), "SET"));
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.aircraft_count == 1);
    CHECK(bench.values.settings.flown().aircraft_address == 0x3C4A21u);
    CHECK(bench.focus() == MenuRow::Aircraft);
}

TEST_CASE("aircraft editor: what Bravo hears of another kept aircraft switches to it") {
    Bench bench;
    bench.values.settings.flown() = named("D-EABC", 0x3C6586);
    REQUIRE(add_aircraft(bench.values.settings, named("D-EFLY", 0x3C4A21), false) == Status::Ok);
    bench.values.detected = heard("D-EFLY", 0x3C4A21);
    bench.focus_on(MenuRow::Detected);
    CHECK(reads_button_key(editor_of(bench, MenuRow::Detected), "USE"));
    CHECK(bench.change() == MenuAction::Use);
    CHECK(bench.values.settings.in_use() == 1);
    CHECK(bench.values.settings.aircraft_count == 2);
}

TEST_CASE("aircraft editor: a full list offers REPLACE and names the aircraft it overwrites" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.values.settings.flown() = named("D-EABC", 0x3C6586);
    for (uint32_t i = 1; i < kAircraftCeiling; i++)
        REQUIRE(add_aircraft(bench.values.settings, named("", 0x3C0000 + i), false) == Status::Ok);
    bench.values.detected = heard("D-EFLY", 0x3C4A21);
    bench.focus_on(MenuRow::Detected);
    const Glass canvas = editor_of(bench, MenuRow::Detected);
    CHECK(reads_button_key(canvas, "REPLACE"));
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_top(0) + kDetectedTypeInset, "REPLACES 3C0007",
                   kMenuScale, false));

    CHECK(bench.change() == MenuAction::Use);
    CHECK(bench.values.settings.in_use() == 7);
    CHECK(std::string(bench.values.settings.flown().callsign) == "D-EFLY");
    CHECK(bench.values.settings.aircraft[0].aircraft_address == 0x3C6586u);
}

TEST_CASE("aircraft editor: what the Go hears from FLARM follows the notice's rule too") {
    Bench bench;
    bench.values.settings.flown() = named("D-EABC", 0, 0xDD0001);
    bench.values.flarm = FlarmDetected{FlarmDetection::Heard, 0xDD1234};
    bench.focus_on(MenuRow::FlarmHeard);
    CHECK(reads_button_key(editor_of(bench, MenuRow::FlarmHeard), "ADD"));
    CHECK(bench.change() == MenuAction::Use);
    CHECK(bench.values.settings.aircraft[0].flarm_id == 0xDD0001u);
    CHECK(bench.values.settings.flown().flarm_id == 0xDD1234u);
}

TEST_CASE("aircraft editor: folded heard rows name what is heard, or why nothing is" *
          doctest::test_suite("main")) {
    MenuValues values = default_menu_values();
    CHECK(value_of(MenuRow::Detected, values) == "UNPAIRED");
    const struct {
        Detection state;
        const char* reads;
    } bravo[] = {{Detection::NotConnected, "NO LINK"},
                 {Detection::Airborne, "IN FLIGHT"},
                 {Detection::NoFix, "NO FIX"},
                 {Detection::Listening, "NOT HEARD"}};
    for (const auto& each : bravo) {
        values.detected.state = each.state;
        CHECK(value_of(MenuRow::Detected, values) == each.reads);
    }
    values.detected = heard("F-JABCDEF", 0x3A4B5C);
    CHECK(value_of(MenuRow::Detected, values) == "F-JABCDEF");
    values.detected = heard("", 0x3A4B5C);
    CHECK(value_of(MenuRow::Detected, values) == "3A4B5C");

    const struct {
        FlarmDetection state;
        const char* reads;
    } flarm[] = {{FlarmDetection::Airborne, "IN FLIGHT"},  {FlarmDetection::NoFix, "NO FIX"},
                 {FlarmDetection::Listening, "NOT HEARD"}, {FlarmDetection::Icao, "ICAO"},
                 {FlarmDetection::Other, "NO ID"},         {FlarmDetection::Heard, "DD1234"}};
    for (const auto& each : flarm) {
        values.flarm = FlarmDetected{each.state, 0xDD1234};
        CHECK(value_of(MenuRow::FlarmHeard, values) == each.reads);
    }

    Bench bench;
    bench.values.detected = heard("F-JABC", 0x3A4B5C);
    bench.values.flarm = FlarmDetected{FlarmDetection::Heard, 0xDD1234};
    const Glass canvas = editor_of(bench, MenuRow::Callsign);
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_text_y(0), "BRAVO", kMenuScale));
    CHECK(reads_at(canvas, kMenuRightX - 6 * kMenuCellWidth, menu_line_text_y(0), "F-JABC",
                   kMenuScale));
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_text_y(4), "FLARM", kMenuScale));
    CHECK(reads_at(canvas, kMenuRightX - 6 * kMenuCellWidth, menu_line_text_y(4), "DD1234",
                   kMenuScale));
}
