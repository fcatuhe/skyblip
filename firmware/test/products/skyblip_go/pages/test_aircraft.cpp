#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/aircraft.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/menu_bench.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

constexpr uint32_t kHeardAddress = 0x3A4B5C;
constexpr uint8_t kGlider = 4;

Detected heard_glider() {
    Detected detected;
    detected.state = Detection::Heard;
    detected.address = kHeardAddress;
    std::strcpy(detected.callsign, "F-JABC");
    detected.aircraft_type = kGlider;
    return detected;
}

Glass aircraft_menu_of(const MenuValues& values, MenuRow focus) {
    MenuSnapshot snapshot;
    snapshot.values = values;
    snapshot.values.aircraft = values.settings.flown();
    snapshot.focus = focus;
    snapshot.submenu = Submenu::AircraftEditor;
    snapshot.focus_index = menu_row_index(snapshot_menu(snapshot), focus);
    Glass canvas;
    draw_menu(canvas, snapshot);
    return canvas;
}

bool reads(const Glass& canvas, const char* text, int scale, bool ink = true) {
    return reads_in(canvas, text, 0, 0, Glass::kWidth, Glass::kHeight, scale, ink);
}

}

TEST_CASE(
    "aircraft: what Bravo heard becomes the aircraft address, the callsign and the type at once" *
    doctest::test_suite("main")) {
    Settings settings = go::defaults();
    CHECK(adopt(heard_glider(), settings.flown()));
    CHECK(settings.flown().aircraft_address == kHeardAddress);
    CHECK(std::string(settings.flown().callsign) == "F-JABC");
    CHECK(settings.flown().aircraft_type == kGlider);
    CHECK(matches(heard_glider(), settings.flown()));

    CHECK_FALSE(adopt(heard_glider(), settings.flown()));
}

TEST_CASE("aircraft: a callsign or a type the transponder does not send is kept as it was") {
    Settings settings = go::defaults();
    std::strcpy(settings.flown().callsign, "TYPED");
    settings.flown().aircraft_type = 6;
    settings.flown().aircraft_address = kHeardAddress;
    Detected detected = heard_glider();
    detected.callsign[0] = 0;
    detected.aircraft_type = 0;
    CHECK_FALSE(adopt(detected, settings.flown()));
    CHECK(settings.flown().aircraft_address == kHeardAddress);
    CHECK(std::string(settings.flown().callsign) == "TYPED");
    CHECK(settings.flown().aircraft_type == 6);
}

TEST_CASE("aircraft: a new address heard with no callsign clears the one stored" *
          doctest::test_suite("main")) {
    Settings settings = go::defaults();
    REQUIRE(adopt(heard_glider(), settings.flown()));
    Detected other = heard_glider();
    other.address = 0x3A0001;
    other.callsign[0] = 0;
    CHECK(adopt(other, settings.flown()));
    CHECK(settings.flown().aircraft_address == 0x3A0001u);
    CHECK(settings.flown().callsign[0] == 0);
}

TEST_CASE("aircraft: nothing but a transponder heard on the ground is ever adopted" *
          doctest::test_suite("main")) {
    for (const Detection state : {Detection::Unpaired, Detection::NotConnected, Detection::Airborne,
                                  Detection::NoFix, Detection::Listening}) {
        Detected detected = heard_glider();
        detected.state = state;
        Settings settings = go::defaults();
        CHECK_FALSE(adopt(detected, settings.flown()));
        CHECK(settings.flown().aircraft_address == kAircraftAddressUnset);
        CHECK_FALSE(matches(detected, settings.flown()));
    }
}

TEST_CASE("aircraft editor: what Bravo heard is on top, the three rows it sets under it") {
    MenuValues values = default_menu_values();
    values.detected = heard_glider();
    const Glass focused = aircraft_menu_of(values, MenuRow::Detected);
    CHECK(reads_heading(focused, kNewAircraftName, Heading::Opened));
    const int top = menu_line_top(0);
    CHECK(reads_at(focused, kMenuLeftX, top + kDetectedTypeInset, "GLIDER", kMenuScale, false));
    CHECK(reads_at(focused, kMenuLeftX, top + kDetectedNameInset, "F-JABC", kCallsignScale, false));
    CHECK(reads_at(focused, kMenuLeftX, top + kDetectedAddressInset, "ADS-B 3A4B5C", kMenuScale,
                   false));
    CHECK(reads_button_key(focused, "SET"));
    for (int line = kDetectedLines; line < kMenuLines; line++)
        CHECK(reads_at(focused, kMenuLeftX, menu_line_text_y(line),
                       menu_row_label(aircraft_editor_menu(false).rows[line - kDetectedLines + 1]),
                       kMenuScale));

    const Glass on_a_row = aircraft_menu_of(values, MenuRow::AircraftAddress);
    CHECK_FALSE(reads(on_a_row, "F-JABC", kCallsignScale));
    CHECK(reads_at(on_a_row, kMenuLeftX, menu_line_text_y(0), kTransponderHeardLabel, kMenuScale));
    CHECK(reads_at(on_a_row, kMenuLeftX, menu_line_text_y(3), "ADS-B", kMenuScale, false));
    CHECK(reads_at(on_a_row, kMenuLeftX, menu_line_text_y(4), kFlarmHeardLabel, kMenuScale));
}

TEST_CASE(
    "aircraft editor: a transponder already stored reads SAME, and the press is spent on "
    "nothing") {
    MenuValues values = default_menu_values();
    values.detected = heard_glider();
    REQUIRE(adopt(values.detected, values.settings.flown()));
    const Glass canvas = aircraft_menu_of(values, MenuRow::Detected);
    CHECK(reads(canvas, "SAME", kMenuScale, false));

    Bench bench;
    bench.values = values;
    bench.focus_on(MenuRow::Detected);
    CHECK(bench.change() == MenuAction::None);
    CHECK(bench.editor.submenu() == Submenu::AircraftEditor);
}

TEST_CASE("aircraft editor: an address is shown where the transponder sends no callsign") {
    MenuValues values = default_menu_values();
    values.detected = heard_glider();
    values.detected.callsign[0] = 0;
    CHECK(reads(aircraft_menu_of(values, MenuRow::Detected), "3A4B5C", kCallsignScale, false));
}

TEST_CASE("aircraft editor: each state with nothing to propose says why, and what to do") {
    const struct {
        Detection state;
        const char* reads;
        const char* detail;
    } cases[] = {
        {Detection::Unpaired, "NOT PAIRED", "PAIR A BRAVO FIRST"},
        {Detection::NotConnected, "NOT CONNECTED", nullptr},
        {Detection::Airborne, "IN FLIGHT", "BRAVO FINDS IT ON THE GROUND"},
        {Detection::NoFix, "NO FIX", "BRAVO FINDS IT ON THE GROUND"},
        {Detection::Listening, "NOT HEARD", "SET THE TRANSPONDER TO ALT"},
    };
    for (const auto& each : cases) {
        CAPTURE(each.reads);
        MenuValues values = default_menu_values();
        values.detected.state = each.state;
        const Glass canvas = aircraft_menu_of(values, MenuRow::Detected);
        CHECK(reads(canvas, each.reads, kMenuScale, false));
        if (each.detail == nullptr) continue;
        char line[kFrameColumns + 1];
        for (int at = take_line(each.detail, 0, line, kFrameColumns); line[0] != 0;
             at = take_line(each.detail, at, line, kFrameColumns))
            CHECK(reads(canvas, line, kMenuScale, false));
    }
}

TEST_CASE("aircraft notice: it names what Bravo heard, and says what each contact does" *
          doctest::test_suite("main")) {
    Glass canvas;
    draw_aircraft_notice(canvas, heard_glider(), {NoticeVerb::Set, 0}, go::defaults(), 30);
    CHECK(reads_heading(canvas, kAircraftNoticeTitle, Heading::Interrupt));
    CHECK(reads_foot_line(canvas, "CANCELS IN 30 S"));
    const BodyLine body[] = {{"GLIDER"}, {"F-JABC", kCallsignScale}, {"ADS-B 3A4B5C"}};
    CHECK(reads_body_above(canvas, Heading::Interrupt, kFootLineY, body, 3));
    CHECK(reads_button_key(canvas, "SET"));
    CHECK(reads_pad_key(canvas, "CLOSE"));
}

TEST_CASE("aircraft editor: EDIT on the aircraft in use opens it, and its last row goes back") {
    Bench bench;
    bench.walk_to(MenuRow::Aircraft);
    CHECK(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.submenu() == Submenu::AircraftList);
    CHECK(bench.focus() == MenuRow::ListedAircraft);
    CHECK(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.submenu() == Submenu::AircraftEditor);
    CHECK(bench.focus() == MenuRow::Detected);
    CHECK(bench.rows() == 6);
    for (int i = 1; i < bench.rows(); i++) CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.focus() == MenuRow::FlarmId);

    CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.editor.submenu() == Submenu::None);
    CHECK(bench.focus() == MenuRow::Aircraft);
    CHECK(bench.editor.active());
}

TEST_CASE("aircraft editor: a press on what Bravo heard stores it and goes back to settings" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.values.detected = heard_glider();
    bench.focus_on(MenuRow::Detected);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.flown().aircraft_address == kHeardAddress);
    CHECK(std::string(bench.values.settings.flown().callsign) == "F-JABC");
    CHECK(bench.editor.submenu() == Submenu::None);
    CHECK(bench.focus() == MenuRow::Aircraft);
    char value[kMenuValueBytes];
    menu_row_value(value, MenuRow::Aircraft, bench.values);
    CHECK(std::string(value) == "F-JABC");
}

TEST_CASE("aircraft editor: a press with nothing heard changes nothing, unpaired it opens BRAVO") {
    Bench bench;
    bench.values.detected.state = Detection::Listening;
    bench.focus_on(MenuRow::Detected);
    CHECK(bench.change() == MenuAction::None);
    CHECK(bench.editor.submenu() == Submenu::AircraftEditor);
    CHECK(bench.values.settings.flown().aircraft_address == kAircraftAddressUnset);

    bench.values.detected.state = Detection::Unpaired;
    CHECK(bench.change() == MenuAction::Open);
    CHECK(bench.editor.opening() == Page::Bravo);
    CHECK_FALSE(bench.editor.active());
}

TEST_CASE("aircraft page: every type name fits the glass where the page prints it") {
    for (const go::AircraftType& type : go::kAircraftTypes) {
        CAPTURE(type.name);
        CHECK(go::kMenuLeftX + static_cast<int>(std::strlen(type.name)) * go::kMenuCellWidth <=
              go::kGlassWidth);
    }
}
