#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/menu.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/menu_bench.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

Aircraft named(const char* callsign, uint32_t address = kAircraftAddressUnset) {
    Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    return aircraft;
}

void keep_three(Bench& bench) {
    Settings& settings = bench.values.settings;
    settings.flown() = named("D-EFLY", 0x3C0001);
    REQUIRE(add_aircraft(settings, named("F-JXYZ", 0x3C0002), false) == Status::Ok);
    REQUIRE(add_aircraft(settings, named("D-1234", 0x3C0003), false) == Status::Ok);
}

void focus_listed(Bench& bench, int index) {
    bench.open(Submenu::AircraftList);
    while (bench.editor.focus_index() != index) bench.move();
}

Glass list_of(const Bench& bench) {
    MenuSnapshot snapshot;
    snapshot.page = Page::Radar;
    snapshot.submenu = Submenu::AircraftList;
    snapshot.values = bench.values;
    snapshot.focus = bench.focus();
    snapshot.focus_index = bench.editor.focus_index();
    Glass canvas;
    draw_menu(canvas, snapshot);
    return canvas;
}

}

TEST_CASE("aircraft list page: each aircraft by name in the order added, the one in use marked" *
          doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    use_aircraft(bench.values.settings, 1);
    focus_listed(bench, 0);
    const Glass canvas = list_of(bench);
    CHECK(reads_heading(canvas, "AIRCRAFT", Heading::Opened));
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_text_y(0), "  D-EFLY", kMenuScale, false));
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_text_y(1), "* F-JXYZ", kMenuScale));
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_text_y(2), "  D-1234", kMenuScale));
    CHECK(reads_at(canvas, kMenuLeftX, menu_line_text_y(3), "  NEW AIRCRAFT", kMenuScale));
    CHECK(reads_button_key(canvas, "USE"));
    CHECK(reads_pad_key(canvas, "NEXT"));
}

TEST_CASE("aircraft list page: the button says EDIT on the one in use and ADD on NEW AIRCRAFT") {
    Bench bench;
    keep_three(bench);
    focus_listed(bench, 0);
    CHECK(reads_button_key(list_of(bench), "EDIT"));
    focus_listed(bench, 3);
    CHECK(bench.focus() == MenuRow::NewAircraft);
    const Glass last = list_of(bench);
    CHECK(reads_button_key(last, "ADD"));
    CHECK(reads_pad_key(last, "BACK"));
}

TEST_CASE("aircraft list page: NEW AIRCRAFT is gone once eight aircraft are kept") {
    Bench bench;
    for (uint32_t i = 1; i < kAircraftCeiling; i++)
        REQUIRE(add_aircraft(bench.values.settings, named("", 0x3C0000 + i), false) == Status::Ok);
    CHECK(aircraft_list_menu(kAircraftCeiling).row_count == kAircraftCeiling);
    bench.open(Submenu::AircraftList);
    CHECK(bench.rows() == kAircraftCeiling);
    for (int i = 1; i < kAircraftCeiling; i++) bench.move();
    CHECK(bench.focus() == MenuRow::ListedAircraft);
    CHECK(bench.editor.focus_index() == kAircraftCeiling - 1);
}

TEST_CASE("aircraft list: USE switches to another aircraft and hands the radar back" *
          doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    bench.open(Submenu::AircraftList);
    CHECK(bench.editor.focus_index() == 0);
    bench.move();
    CHECK(bench.change() == MenuAction::Use);
    CHECK(std::string(bench.values.settings.flown().callsign) == "F-JXYZ");
    CHECK_FALSE(bench.editor.active());
    CHECK(std::string(bench.values.settings.aircraft[1].callsign) == "F-JXYZ");
}

TEST_CASE("aircraft list: the pad past the last row goes back to AIRCRAFT in the settings") {
    Bench bench;
    keep_three(bench);
    focus_listed(bench, 3);
    CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.editor.submenu() == Submenu::None);
    CHECK(bench.focus() == MenuRow::Aircraft);
}

TEST_CASE("aircraft list: NEW AIRCRAFT opens a draft that stores nothing until a field is saved" *
          doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    focus_listed(bench, 3);
    CHECK(bench.change() == MenuAction::Moved);
    CHECK(bench.editor.submenu() == Submenu::AircraftEditor);
    CHECK(bench.editor.drafting());
    CHECK(bench.rows() == 6);
    CHECK(bench.values.settings.aircraft_count == 3);

    while (bench.focus() != MenuRow::FlarmId) bench.move();
    CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.editor.submenu() == Submenu::None);
    CHECK_FALSE(bench.editor.drafting());
    CHECK(bench.values.settings.aircraft_count == 3);
    CHECK(std::string(bench.values.settings.flown().callsign) == "D-EFLY");
}

TEST_CASE("aircraft list: the draft's first saved field stores it and puts it in use" *
          doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    focus_listed(bench, 3);
    REQUIRE(bench.change() == MenuAction::Moved);
    bench.walk_to(MenuRow::Callsign);
    REQUIRE(bench.change() == MenuAction::Moved);
    CHECK(bench.type("N") == MenuAction::Moved);
    for (int i = 1; i < kCallsignCharacters - 1; i++) bench.change();
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.aircraft_count == 4);
    CHECK(bench.values.settings.in_use() == 3);
    CHECK(std::string(bench.values.settings.flown().callsign) == "N");
    CHECK_FALSE(bench.editor.drafting());
    CHECK(bench.rows() == 7);
}

TEST_CASE("aircraft list: a typed ADS-B address another aircraft has is refused and named") {
    Bench bench;
    keep_three(bench);
    bench.focus_on(MenuRow::AircraftAddress);
    REQUIRE(bench.change() == MenuAction::Moved);
    bench.type("3C0002");
    CHECK(bench.editor.editing());
    CHECK(bench.editor.refusal() == MenuEditor::Refusal::Taken);
    CHECK(std::string(bench.editor.name()) == "F-JXYZ");
    CHECK(bench.values.settings.flown().aircraft_address == 0x3C0001u);

    CallsignSnapshot field;
    field.title = menu_row_label(MenuRow::AircraftAddress);
    field.text = bench.editor.text();
    field.taken_by = bench.editor.name();
    Glass canvas;
    draw_callsign(canvas, field);
    CHECK(reads_in(canvas, kTakenText, 0, kOwnTransponderY, kGlassWidth, kKeyTop, kMenuScale));
    CHECK(reads_in(canvas, "F-JXYZ", 0, kOwnTransponderY, kGlassWidth, kKeyTop, kMenuScale));
}

TEST_CASE("aircraft list: DELETE asks, and lands on the list with the one used before in use" *
          doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    use_aircraft(bench.values.settings, 2);
    use_aircraft(bench.values.settings, 1);
    bench.focus_on(MenuRow::Delete);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.clearing());
    CHECK(std::string(bench.editor.name()) == "F-JXYZ");
    CHECK(bench.values.settings.aircraft_count == 3);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.aircraft_count == 2);
    CHECK(std::string(bench.values.settings.flown().callsign) == "D-1234");
    CHECK(bench.editor.submenu() == Submenu::AircraftList);
    CHECK(bench.editor.focus_index() == bench.values.settings.in_use());
}

TEST_CASE("aircraft list: the pad on the DELETE question keeps the aircraft") {
    Bench bench;
    keep_three(bench);
    bench.focus_on(MenuRow::Delete);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.clearing());
    CHECK(bench.move() == MenuAction::Moved);
    CHECK_FALSE(bench.editor.clearing());
    CHECK(bench.values.settings.aircraft_count == 3);
}

TEST_CASE("aircraft list: DELETE is not offered for the only aircraft") {
    Bench bench;
    bench.open(Submenu::AircraftEditor);
    CHECK(bench.rows() == 6);
    CHECK(menu_row_index(aircraft_editor_menu(false), MenuRow::Delete) < 0);
}

TEST_CASE("aircraft editor: a heard row grows to its block on focus and the editor scrolls to it") {
    const Menu menu = aircraft_editor_menu(true);
    CHECK(editor_row_lines(MenuRow::Detected, MenuRow::Detected) == kDetectedLines);
    CHECK(editor_row_lines(MenuRow::Detected, MenuRow::Callsign) == 1);
    CHECK(editor_first_row(menu, menu_row_index(menu, MenuRow::Detected)) == 0);
    CHECK(editor_first_row(menu, menu_row_index(menu, MenuRow::AircraftType)) == 0);
    const int flarm = menu_row_index(menu, MenuRow::FlarmHeard);
    int lines = 0;
    for (int i = editor_first_row(menu, flarm); i <= flarm; i++)
        lines += editor_row_lines(menu.rows[i], MenuRow::FlarmHeard);
    CHECK(lines <= kMenuLines);
    CHECK(editor_first_row(menu, menu_row_index(menu, MenuRow::Delete)) == 0);
}

TEST_CASE(
    "aircraft editor: a list changed under an open field goes back to the list, storing "
    "nothing" *
    doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    bench.focus_on(MenuRow::AircraftAddress);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.editing());

    REQUIRE(add_aircraft(bench.values.settings, named("N12345"), true) == Status::Ok);
    CHECK(bench.run(100) == MenuAction::Moved);
    CHECK_FALSE(bench.editor.editing());
    CHECK(bench.editor.submenu() == Submenu::AircraftList);
    CHECK(bench.editor.focus_index() == 3);
    CHECK(bench.values.settings.flown().aircraft_address == kAircraftAddressUnset);
    CHECK(bench.values.settings.aircraft[0].aircraft_address == 0x3C0001u);
}

TEST_CASE("aircraft editor: a DELETE question whose list changed deletes nothing" *
          doctest::test_suite("main")) {
    Bench bench;
    keep_three(bench);
    bench.focus_on(MenuRow::Delete);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.clearing());

    use_aircraft(bench.values.settings, 2);
    bench.editor.button(bench.now_ms);
    CHECK(bench.run(100) == MenuAction::Moved);
    CHECK_FALSE(bench.editor.clearing());
    CHECK(bench.values.settings.aircraft_count == 3);
    CHECK(bench.editor.submenu() == Submenu::AircraftList);
}

TEST_CASE("aircraft editor: its own saves keep it open on the aircraft it edits") {
    Bench bench;
    keep_three(bench);
    bench.focus_on(MenuRow::AircraftType);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.editor.submenu() == Submenu::AircraftEditor);
    CHECK(bench.focus() == MenuRow::AircraftType);
}
