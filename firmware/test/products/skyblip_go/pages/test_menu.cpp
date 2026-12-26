#include <cstring>
#include <initializer_list>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/menu_bench.h"
#include "test/support/menu_route.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

using ui::kCellWidth;
using ui::kCharacterHeight;

constexpr int kAircraftAddressTextX =
    (Glass::kWidth - kAircraftAddressCharacters * kCallsignCellWidth) / 2;

struct Drawn {
    Glass canvas;
    MenuSnapshot snapshot;
};

int line_of(const Drawn& drawn, MenuRow row) {
    const Menu menu = snapshot_menu(drawn.snapshot);
    const int index = menu_row_index(menu, row);
    if (drawn.snapshot.submenu != Submenu::AircraftEditor)
        return index - menu_first_row(menu, drawn.snapshot.focus_index);
    int line = 0;
    for (int i = editor_first_row(menu, drawn.snapshot.focus_index); i < index; i++)
        line += editor_row_lines(menu.rows[i], drawn.snapshot.focus);
    return line;
}

bool row_label_reads(const Drawn& drawn, MenuRow row, bool focused) {
    return reads_at(drawn.canvas, kMenuLeftX, menu_line_text_y(line_of(drawn, row)),
                    menu_row_label(row), kMenuScale, !focused);
}

bool row_value_reads(const Drawn& drawn, MenuRow row, const char* value, bool focused) {
    return reads_at(drawn.canvas,
                    kMenuRightX - static_cast<int>(std::strlen(value)) * kMenuCellWidth,
                    menu_line_text_y(line_of(drawn, row)), value, kMenuScale, !focused);
}

Drawn drawn_of(Page page, Submenu submenu, const MenuValues& values, MenuRow focus) {
    Drawn drawn;
    drawn.snapshot.page = page;
    drawn.snapshot.submenu = submenu;
    drawn.snapshot.values = values;
    drawn.snapshot.values.aircraft = values.settings.flown();
    drawn.snapshot.focus = focus;
    drawn.snapshot.focus_index = menu_row_index(snapshot_menu(drawn.snapshot), focus);
    draw_menu(drawn.canvas, drawn.snapshot);
    return drawn;
}

Drawn page_of(Page page, const MenuValues& values, MenuRow focus) {
    return drawn_of(page, page == Page::Radar ? submenu_holding(focus) : Submenu::None, values,
                    focus);
}

Drawn aircraft_of(const MenuValues& values, MenuRow focus) {
    return drawn_of(Page::Radar, Submenu::AircraftEditor, values, focus);
}

}

TEST_CASE("radar menu: every row names what it holds, and the focused one is reversed out" *
          doctest::test_suite("main")) {
    MenuValues values = default_menu_values();
    std::strcpy(values.settings.flown().callsign, "F-JABCDEF");
    values.settings.alarm = go::Alarm::Soft;

    const Drawn drawn = page_of(Page::Radar, values, MenuRow::Alarm);

    CHECK(row_label_reads(drawn, MenuRow::Light, false));
    CHECK(row_value_reads(drawn, MenuRow::Light, "OFF", false));
    CHECK(row_label_reads(drawn, MenuRow::Aircraft, false));
    CHECK(row_value_reads(drawn, MenuRow::Aircraft, "F-JABC", false));
    CHECK(row_value_reads(drawn, MenuRow::Range, "4 NM", false));
    CHECK(row_label_reads(drawn, MenuRow::Setup, false));
    const Drawn setup = page_of(Page::Radar, values, MenuRow::Units);
    CHECK(row_value_reads(setup, MenuRow::Plot, "ALL", false));
    CHECK(row_value_reads(setup, MenuRow::Units, "NAUTICAL", true));
    CHECK(reads_heading(setup.canvas, "SETUP", Heading::Opened));

    CHECK(row_label_reads(drawn, MenuRow::Alarm, true));
    CHECK(row_value_reads(drawn, MenuRow::Alarm, "SOFT", true));
    CHECK_FALSE(row_label_reads(drawn, MenuRow::Alarm, false));

    int bars = 0;
    for (int line = 0; line < menu_for(Page::Radar).row_count; line++)
        if (row_label_reads(drawn, menu_for(Page::Radar).rows[line], true)) bars++;
    CHECK(bars == 1);
    CHECK(reads_heading(drawn.canvas, "SETTINGS", Heading::Opened));
    CHECK(reads_button_key(drawn.canvas, "CHANGE"));
    CHECK(reads_pad_key(drawn.canvas, "NEXT"));

    CHECK(menu_line_top(kMenuLines - 1) + kMenuRowHeight <= kKeyTop);

    CHECK(2 * kMenuTextInset + kCharacterHeight * kMenuScale == kMenuBarHeight);
}

TEST_CASE("radar menu: a paired Go that cannot sound reads BRAVO LOUD whole on its alarm row") {
    MenuValues values = default_menu_values();
    values.sounds = false;
    values.settings.bravo = events::BluetoothAddress{1, {0x2A, 0x3F, 0x11, 0x22, 0x33, 0xC4}};
    values.settings.alarm = go::Alarm::Loud;
    const Drawn drawn = page_of(Page::Radar, values, MenuRow::Alarm);
    CHECK(row_label_reads(drawn, MenuRow::Alarm, true));
    CHECK(row_value_reads(drawn, MenuRow::Alarm, "BRAVO LOUD", true));
}

TEST_CASE("radar menu: LIGHT, AIRCRAFT, RANGE, ALARM and SETUP fit the glass with no scrolling") {
    MenuValues values = default_menu_values();
    values.settings.alarm = go::Alarm::Visual;
    const Menu menu = menu_for(Page::Radar);
    REQUIRE(menu.row_count == 5);
    CHECK(menu.row_count <= kMenuLines);
    const MenuRow order[] = {MenuRow::Light, MenuRow::Aircraft, MenuRow::Range, MenuRow::Alarm,
                             MenuRow::Setup};
    for (int i = 0; i < menu.row_count; i++) CHECK(menu.rows[i] == order[i]);

    const Drawn last = page_of(Page::Radar, values, MenuRow::Setup);
    CHECK(line_of(last, MenuRow::Light) == 0);
    CHECK(line_of(last, MenuRow::Setup) == 4);
    CHECK(row_value_reads(last, MenuRow::Alarm, "VISUAL", false));
    CHECK(row_label_reads(last, MenuRow::Setup, true));
    CHECK(reads_button_key(last.canvas, "OPEN"));
    CHECK(reads_pad_key(last.canvas, "BACK"));
}

TEST_CASE("setup menu: UNITS, PLOT, BRAVO, MODE S and POWER, the last one going back") {
    MenuValues values = default_menu_values();
    const Menu menu = setup_menu();
    const MenuRow order[] = {MenuRow::Units, MenuRow::Plot, MenuRow::Bravo, MenuRow::ModeS,
                             MenuRow::Power};
    REQUIRE(menu.row_count == 5);
    for (int i = 0; i < menu.row_count; i++) CHECK(menu.rows[i] == order[i]);

    const Drawn last = page_of(Page::Radar, values, MenuRow::Power);
    CHECK(line_of(last, MenuRow::Units) == 0);
    CHECK(row_label_reads(last, MenuRow::Power, true));
    CHECK(row_value_reads(last, MenuRow::Power, "BUTTON", true));
    CHECK(reads_pad_key(last.canvas, "BACK"));

    values.settings.power_switch = power::Switch::Cable;
    CHECK(row_value_reads(page_of(Page::Radar, values, MenuRow::Power), MenuRow::Power, "CABLE",
                          true));
}

TEST_CASE("menu page: the button's key names what a press does to the focused row" *
          doctest::test_suite("main")) {
    const MenuValues values = default_menu_values();
    CHECK(reads_button_key(page_of(Page::Radar, values, MenuRow::Units).canvas, "CHANGE"));
    CHECK(reads_button_key(page_of(Page::Radar, values, MenuRow::Bravo).canvas, "OPEN"));
    CHECK(reads_button_key(page_of(Page::Radar, values, MenuRow::Aircraft).canvas, "OPEN"));
    CHECK(reads_button_key(page_of(Page::Nearby, values, MenuRow::Status).canvas, "OPEN"));
    CHECK(reads_heading(page_of(Page::Nearby, values, MenuRow::Status).canvas, "DIAGNOSTICS",
                        Heading::Opened));
}

TEST_CASE("aircraft editor: the ADS-B row shows the six hex digits stored, or NONE") {
    MenuValues values = default_menu_values();
    char value[kMenuValueBytes];
    menu_row_value(value, MenuRow::AircraftAddress, values);
    CHECK(std::string(value) == "NONE");
    values.aircraft.aircraft_address = 0x3C6586;
    menu_row_value(value, MenuRow::AircraftAddress, values);
    CHECK(std::string(value) == "3C6586");
    values.aircraft.aircraft_address = 0x00A0F1;
    values.settings.flown().aircraft_address = 0x00A0F1;
    menu_row_value(value, MenuRow::AircraftAddress, values);
    CHECK(std::string(value) == "00A0F1");

    const Drawn drawn = aircraft_of(values, MenuRow::AircraftAddress);
    CHECK(row_label_reads(drawn, MenuRow::AircraftAddress, true));
    CHECK(row_value_reads(drawn, MenuRow::AircraftAddress, "00A0F1", true));
}

TEST_CASE("menu page: no label and value a row can hold meet at double height") {
    MenuValues values = default_menu_values();
    std::strcpy(values.settings.flown().callsign, "F-JABCDEF");
    values.settings.flown().aircraft_address = 0xFFFFFF;
    for (const Menu& menu : {menu_for(Page::Radar), menu_for(Page::Nearby), setup_menu(),
                             aircraft_editor_menu(true)}) {
        for (int i = 0; i < menu.row_count; i++) {
            const int label_end =
                kMenuLeftX +
                static_cast<int>(std::strlen(menu_row_label(menu.rows[i]))) * kMenuCellWidth;
            CHECK(label_end <= kMenuRightX);
            for (uint8_t type = 0; type < 18; type++) {
                values.settings.flown().aircraft_type = type;
                values.aircraft = values.settings.flown();
                for (Units units : {Units::Nautical, Units::Metric}) {
                    values.settings.units = units;
                    for (int step = 0; step < kRangeStepCount; step++) {
                        values.settings.range_step = step;
                        char value[kMenuValueBytes];
                        const int written = menu_row_value(value, menu.rows[i], values);
                        CHECK(label_end <= kMenuRightX - written * kMenuCellWidth);
                    }
                }
            }
        }
    }
}

TEST_CASE("menu page: a menu is titled what it holds, not the page a thumb came from") {
    CHECK(std::strcmp(menu_title(Page::Radar), "SETTINGS") == 0);
    CHECK(std::strcmp(menu_title(Page::Nearby), "DIAGNOSTICS") == 0);

    const MenuValues values = default_menu_values();
    for (Page page : {Page::Radar, Page::Nearby}) {
        const Drawn drawn = page_of(page, values, menu_for(page).rows[0]);
        CHECK(fits_a_line(menu_title(page)));
        CHECK(reads_heading(drawn.canvas, menu_title(page), Heading::Opened));
    }
}

TEST_CASE("menu page: a page with nothing behind it opens no menu at all") {
    for (Page page : {Page::SixPack, Page::GMeter, Page::Status, Page::RfCheck, Page::Satellites,
                      Page::RadioLog, Page::BravoLog, Page::SelfTest})
        CHECK(menu_for(page).row_count == 0);

    MenuEditor editor;
    editor.enter(Page::Status, 1000);
    CHECK_FALSE(editor.active());
}

TEST_CASE("menu page: a category the phone stored but the page does not name is still shown") {
    MenuValues values = default_menu_values();
    values.settings.flown().aircraft_type = 13;
    const Drawn menu = aircraft_of(values, MenuRow::AircraftAddress);
    CHECK(row_value_reads(menu, MenuRow::AircraftType, "CODE 13", false));

    CHECK(next_aircraft_type(13) == 0);
}

TEST_CASE(
    "menu page: Issue 2's rotorcraft, hang-glider and paramotor are choices, and the list closes") {
    const struct {
        uint8_t code;
        const char* name;
    } kIssue2[] = {{3, "LIGHT HELI"}, {15, "HEAVY HELI"}, {16, "HANG GLIDER"}, {17, "PARAMOTOR"}};
    for (const auto& type : kIssue2) {
        CAPTURE(int(type.code));
        MenuValues values = default_menu_values();
        values.settings.flown().aircraft_type = type.code;
        const Drawn menu = aircraft_of(values, MenuRow::AircraftAddress);
        CHECK(row_value_reads(menu, MenuRow::AircraftType, type.name, false));
    }
    CHECK(next_aircraft_type(10) == 15);
    CHECK(next_aircraft_type(15) == 16);
    CHECK(next_aircraft_type(16) == 17);
    CHECK(next_aircraft_type(17) == 0);
}

TEST_CASE("menu page: the UAV categories are not a choice a pilot can make on the glass") {
    MenuValues values = default_menu_values();
    values.settings.flown().aircraft_type = 11;
    const Drawn menu = aircraft_of(values, MenuRow::AircraftAddress);
    CHECK(row_value_reads(menu, MenuRow::AircraftType, "CODE 11", false));
    CHECK(next_aircraft_type(11) == 0);
}

TEST_CASE("callsign page: the characters stand at a size a thumb can check, with a bar under one") {
    CallsignSnapshot field;
    field.text = "F-JABC   ";
    field.cursor = 3;

    Glass canvas;
    draw_callsign(canvas, field);
    CHECK(reads_heading(canvas, "CALLSIGN", Heading::Opened));
    CHECK(reads_at(canvas, kCallsignTextX, kCallsignTextY, "F-JABC", kCallsignScale));

    const int at = kCallsignTextX + field.cursor * kCallsignCellWidth;
    CHECK(canvas.get_pixel(at, kCallsignCursorY));
    CHECK(canvas.get_pixel(at + 5 * kCallsignScale - 1, kCallsignCursorY));
    CHECK_FALSE(canvas.get_pixel(at - 2, kCallsignCursorY));
    CHECK_FALSE(canvas.get_pixel(at + kCallsignCellWidth, kCallsignCursorY));

    CHECK(reads_pad_key(canvas, kFieldChangeVerb));
    CHECK(reads_button_key(canvas, kFieldNextVerb));
}

TEST_CASE("callsign page: on the last character the button's key says it saves" *
          doctest::test_suite("main")) {
    CallsignSnapshot field;
    field.text = "F-JABC   ";
    field.cursor = 8;
    Glass canvas;
    draw_callsign(canvas, field);
    CHECK(reads_button_key(canvas, kFieldSaveVerb));
    CHECK_FALSE(reads_button_key(canvas, kFieldNextVerb));
}

TEST_CASE("callsign page: the button's key says it erases when the bar is on a blank first one") {
    CallsignSnapshot field;
    field.text = "  JABC   ";
    field.cursor = 0;
    field.clears = callsign_press_clears(field.text, field.cursor);
    REQUIRE(field.clears);

    Glass canvas;
    draw_callsign(canvas, field);
    CHECK(reads_button_key(canvas, kFieldEraseVerb));

    field.cursor = 1;
    field.clears = callsign_press_clears(field.text, field.cursor);
    CHECK_FALSE(field.clears);
    draw_callsign(canvas, field);
    CHECK(reads_button_key(canvas, kFieldNextVerb));
    CHECK_FALSE(reads_button_key(canvas, kFieldEraseVerb));
}

TEST_CASE(
    "aircraft address page: six hex digits stand centred at the callsign's size, under its title") {
    CallsignSnapshot field;
    field.title = menu_row_label(MenuRow::AircraftAddress);
    field.text = "3C6586";
    field.cursor = 5;

    Glass canvas;
    draw_callsign(canvas, field);
    CHECK(reads_heading(canvas, "ADS-B", Heading::Opened));
    CHECK(reads_at(canvas, kAircraftAddressTextX, kCallsignTextY, "3C6586", kCallsignScale));
    CHECK(kAircraftAddressTextX -
              (Glass::kWidth - kAircraftAddressTextX - 6 * kCallsignCellWidth) <=
          1);

    const int at = kAircraftAddressTextX + field.cursor * kCallsignCellWidth;
    CHECK(canvas.get_pixel(at, kCallsignCursorY));
    CHECK_FALSE(canvas.get_pixel(at - 2, kCallsignCursorY));
    CHECK(reads_pad_key(canvas, kFieldChangeVerb));
    CHECK(reads_button_key(canvas, kFieldSaveVerb));
}

TEST_CASE("aircraft address page: a clear shows the address it throws away and what that costs" *
          doctest::test_suite("main")) {
    ClearSnapshot clear;
    clear.title = menu_row_label(MenuRow::AircraftAddress);
    clear.text = "3C6586";

    Glass canvas;
    draw_clear(canvas, clear);
    CHECK(reads_heading(canvas, "ADS-B", Heading::Opened));
    CHECK(reads_pad_key(canvas, kFieldKeepVerb));
    CHECK(reads_button_key(canvas, kFieldEraseVerb));
    const BodyLine body[] = {{"3C6586", kCallsignScale},
                             {""},
                             {kAircraftAddressClearLines[0]},
                             {kAircraftAddressClearLines[1]},
                             {kAircraftAddressClearLines[2]}};
    CHECK(reads_body(canvas, Heading::Opened, true, body, 5));
}

TEST_CASE("menu page: the aircraft address ring is blank, 0 to 9, A to F, and back") {
    CHECK(next_hex_character(' ') == '0');
    CHECK(next_hex_character('0') == '1');
    CHECK(next_hex_character('9') == 'A');
    CHECK(next_hex_character('A') == 'B');
    CHECK(next_hex_character('F') == ' ');
}

TEST_CASE("menu page: six typed hex digits are an address, and a blank or 000000 is none") {
    CHECK(hex_typed("3C6586") == 0x3C6586u);
    CHECK(hex_typed("FFFFFF") == 0xFFFFFFu);
    CHECK(hex_typed("00A0F1") == 0x00A0F1u);
    CHECK(hex_typed("3C65 6") == kAircraftAddressUnset);
    CHECK(hex_typed("      ") == kAircraftAddressUnset);
    CHECK(hex_typed("000000") == kAircraftAddressUnset);
}

TEST_CASE("menu page: the callsign ring is blank, dash, A to Z, 0 to 9, and back") {
    CHECK(next_callsign_character(' ') == '-');
    CHECK(next_callsign_character('-') == 'A');
    CHECK(next_callsign_character('A') == 'B');
    CHECK(next_callsign_character('Z') == '0');
    CHECK(next_callsign_character('0') == '1');
    CHECK(next_callsign_character('9') == ' ');
}

TEST_CASE("menu page: a stored callsign keeps its blanks inside and drops the ones at the end") {
    char out[kCallsignBytes] = {0};
    CHECK(callsign_stored(out, "F-JABC   ") == 6);
    CHECK(std::string(out) == "F-JABC");
    CHECK(callsign_stored(out, "         ") == 0);
    CHECK(out[0] == 0);
    CHECK(callsign_stored(out, "F-J ABC  ") == 7);
    CHECK(std::string(out) == "F-J ABC");
    CHECK(callsign_stored(out, "ABCDEFGHI") == 9);
    CHECK(std::string(out) == "ABCDEFGHI");
}

TEST_CASE("menu editor: a metric pilot steps whole kilometres, not a converted mile") {
    Bench bench;
    bench.values.settings.units = Units::Metric;
    bench.focus_on(MenuRow::Range);

    const Drawn menu = page_of(Page::Radar, bench.values, MenuRow::Range);
    CHECK(row_value_reads(menu, MenuRow::Range, "8 KM", true));

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(range_value(bench.values.settings.range_step, Units::Metric) == 16);
    CHECK(range_metres(bench.values.settings.range_step, Units::Metric) == 16000);

    CHECK(range_value(bench.values.settings.range_step, Units::Nautical) == 8);
    CHECK(range_metres(bench.values.settings.range_step, Units::Nautical) == 8 * kMetresPerNm);
}

TEST_CASE("setup menu: MODE S stands under BRAVO and reads ON or OFF") {
    MenuValues values = default_menu_values();
    const Menu menu = setup_menu();
    CHECK(menu_row_index(menu, MenuRow::ModeS) == menu_row_index(menu, MenuRow::Bravo) + 1);
    CHECK(
        row_value_reads(page_of(Page::Radar, values, MenuRow::ModeS), MenuRow::ModeS, "ON", true));

    values.settings.mode_s = false;
    CHECK(
        row_value_reads(page_of(Page::Radar, values, MenuRow::ModeS), MenuRow::ModeS, "OFF", true));
}
