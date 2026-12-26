#include <cstring>
#include <initializer_list>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/menu_bench.h"

using namespace skyblip;
using namespace skyblip::go;

TEST_CASE("nearby menu: every row opens a page rather than changing a value" *
          doctest::test_suite("main")) {
    const Menu menu = menu_for(Page::Nearby);
    REQUIRE(menu.row_count == 6);
    CHECK(menu.rows[0] == MenuRow::Status);
    CHECK(menu.rows[1] == MenuRow::RfCheck);
    for (int i = 0; i < menu.row_count; i++) CHECK(opens_a_page(menu.rows[i]));
    CHECK(page_behind(MenuRow::RadioLog) == Page::RadioLog);
    CHECK(page_behind(MenuRow::BravoLog) == Page::BravoLog);
    CHECK(page_behind(MenuRow::Satellites) == Page::Satellites);
    CHECK(page_behind(MenuRow::Status) == Page::Status);
    CHECK(page_behind(MenuRow::RfCheck) == Page::RfCheck);
    CHECK(page_behind(MenuRow::SelfTest) == Page::SelfTest);

    Bench bench(Page::Nearby);
    bench.focus_on(MenuRow::Status);
    CHECK(bench.change() == MenuAction::Open);
    CHECK(bench.editor.opening() == Page::Status);
    CHECK_FALSE(bench.editor.active());
}

TEST_CASE("menu editor: the pad moves down a row, the button changes the row it is on" *
          doctest::test_suite("main")) {
    Bench bench;
    CHECK(bench.focus() == MenuRow::Light);

    CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.focus() == MenuRow::Aircraft);
    CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.focus() == MenuRow::Range);
    CHECK(bench.move() == MenuAction::Moved);
    CHECK(bench.focus() == MenuRow::Alarm);

    CHECK(bench.values.settings.alarm == go::Alarm::Loud);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.focus() == MenuRow::Alarm);
    CHECK(bench.values.settings.alarm == go::Alarm::Soft);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.alarm == go::Alarm::Visual);
}

TEST_CASE("menu editor: the light is the first row, and presses step its brightness in place") {
    Bench bench;
    REQUIRE(bench.focus() == MenuRow::Light);
    REQUIRE(bench.values.light == ports::Backlight::Off);
    const go::Settings before = bench.values.settings;

    const struct {
        ports::Backlight level;
        const char* label;
    } steps[] = {
        {ports::Backlight::Low, "LOW"},
        {ports::Backlight::Medium, "MEDIUM"},
        {ports::Backlight::High, "HIGH"},
        {ports::Backlight::Off, "OFF"},
    };

    char value[kMenuValueBytes];
    for (const auto& step : steps) {
        CHECK(bench.change() == MenuAction::Light);
        CHECK(bench.values.light == step.level);
        CHECK(bench.editor.active());
        CHECK(bench.focus() == MenuRow::Light);
        menu_row_value(value, MenuRow::Light, bench.values);
        CHECK(std::string(value) == step.label);
    }

    CHECK(before.flown().aircraft_type == bench.values.settings.flown().aircraft_type);
    CHECK(before.alarm == bench.values.settings.alarm);
}

TEST_CASE("menu editor: the callsign is rolled a character at a time and stored at the end" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::Callsign);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.editing());
    CHECK(std::string(bench.editor.text()) == "         ");
    CHECK(bench.editor.cursor() == 0);

    const MenuRow focused = bench.focus();
    for (int i = 0; i < 6; i++) bench.move();
    CHECK(bench.focus() == focused);
    CHECK(bench.editor.text()[0] == 'E');
    CHECK(bench.editor.cursor() == 0);

    CHECK(bench.change() == MenuAction::Moved);
    CHECK(bench.editor.cursor() == 1);
    bench.move();
    CHECK(bench.editor.text()[1] == '-');
    for (int i = 2; i < kCallsignCharacters; i++) CHECK(bench.change() == MenuAction::Moved);
    CHECK(bench.editor.cursor() == kCallsignCharacters - 1);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK_FALSE(bench.editor.editing());
    CHECK(std::string(bench.values.settings.flown().callsign) == "E-");
    CHECK(bench.focus() == MenuRow::Callsign);
}

TEST_CASE("menu editor: the callsign field opens on what is stored") {
    Bench bench;
    std::memcpy(bench.values.settings.flown().callsign, "F-JABC", 7);
    bench.focus_on(MenuRow::Callsign);
    REQUIRE(bench.change() == MenuAction::Moved);
    CHECK(std::string(bench.editor.text()) == "F-JABC   ");

    for (int i = 1; i < kCallsignCharacters; i++) bench.change();
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(std::string(bench.values.settings.flown().callsign) == "F-JABC");
}

TEST_CASE("menu editor: a press on a blank first character removes the stored name" *
          doctest::test_suite("main")) {
    Bench bench;
    std::memcpy(bench.values.settings.flown().callsign, "F-JABC", 7);
    bench.focus_on(MenuRow::Callsign);
    REQUIRE(bench.change() == MenuAction::Moved);

    for (int i = 0; i < 40 && bench.editor.text()[0] != ' '; i++) bench.move();
    REQUIRE(bench.editor.text()[0] == ' ');
    REQUIRE(bench.editor.cursor() == 0);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK_FALSE(bench.editor.editing());
    CHECK(bench.values.settings.flown().callsign[0] == 0);
    CHECK(bench.focus() == MenuRow::Callsign);
}

TEST_CASE("menu editor: a blank first character on an unnamed device stores nothing") {
    Bench bench;
    bench.focus_on(MenuRow::Callsign);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.text()[0] == ' ');

    CHECK(bench.change() == MenuAction::Moved);
    CHECK_FALSE(bench.editor.editing());
    CHECK(bench.values.settings.flown().callsign[0] == 0);
}

TEST_CASE("menu editor: a field nobody finished stores nothing") {
    Bench bench;
    std::memcpy(bench.values.settings.flown().callsign, "F-JABC", 7);
    bench.focus_on(MenuRow::Callsign);
    REQUIRE(bench.change() == MenuAction::Moved);
    for (int i = 0; i < 3; i++) bench.move();
    REQUIRE(bench.editor.text()[0] != 'F');

    CHECK(bench.run(MenuEditor::kIdleReturnHoldMs + 100) == MenuAction::Leave);
    CHECK_FALSE(bench.editor.editing());
    CHECK(std::string(bench.values.settings.flown().callsign) == "F-JABC");
}

namespace {

void type(Bench& bench, const char* wanted) {
    for (int at = 0; wanted[at] != 0; at++) {
        for (int i = 0; i < 40 && bench.editor.text()[at] != wanted[at]; i++) bench.move();
        REQUIRE(bench.editor.text()[at] == wanted[at]);
        if (wanted[at + 1] != 0) REQUIRE(bench.change() == MenuAction::Moved);
    }
}

}

TEST_CASE("menu editor: the aircraft address is typed in hex, six digits, and stored on the last" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::AircraftAddress);
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.editing());
    CHECK(bench.editor.field() == MenuRow::AircraftAddress);
    CHECK(std::string(bench.editor.text()) == "      ");

    type(bench, "3C6586");
    CHECK(bench.editor.cursor() == kAircraftAddressCharacters - 1);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK_FALSE(bench.editor.editing());
    CHECK(bench.values.settings.flown().aircraft_address == 0x3C6586u);
    CHECK(bench.focus() == MenuRow::AircraftAddress);

    REQUIRE(bench.change() == MenuAction::Moved);
    CHECK(std::string(bench.editor.text()) == "3C6586");
}

TEST_CASE("menu editor: an aircraft address with a digit left blank stores nothing") {
    Bench bench;
    bench.values.settings.flown().aircraft_address = 0x3C6586;
    bench.focus_on(MenuRow::AircraftAddress);
    REQUIRE(bench.change() == MenuAction::Moved);
    for (int at = 0; at < kAircraftAddressCharacters - 1; at++)
        REQUIRE(bench.change() == MenuAction::Moved);
    for (int i = 0; i < 40 && bench.editor.text()[kAircraftAddressCharacters - 1] != ' '; i++)
        bench.move();
    REQUIRE(std::string(bench.editor.text()) == "3C658 ");

    CHECK(bench.change() == MenuAction::Moved);
    CHECK_FALSE(bench.editor.editing());
    CHECK(bench.values.settings.flown().aircraft_address == 0x3C6586u);
}

TEST_CASE(
    "menu editor: clearing the aircraft address is asked again: the button clears, the pad keeps") {
    Bench bench;
    bench.values.settings.flown().aircraft_address = 0x3C6586;
    bench.focus_on(MenuRow::AircraftAddress);

    for (const bool confirm : {false, true}) {
        CAPTURE(confirm);
        REQUIRE(bench.change() == MenuAction::Moved);
        type(bench, " ");
        CHECK(bench.change() == MenuAction::Moved);
        REQUIRE(bench.editor.clearing());
        CHECK(std::string(bench.editor.text()) == "3C6586");
        CHECK(bench.values.settings.flown().aircraft_address == 0x3C6586u);

        if (confirm) {
            CHECK(bench.change() == MenuAction::Changed);
            CHECK(bench.values.settings.flown().aircraft_address == kAircraftAddressUnset);
        } else {
            CHECK(bench.move() == MenuAction::Moved);
            CHECK(bench.values.settings.flown().aircraft_address == 0x3C6586u);
        }
        CHECK_FALSE(bench.editor.clearing());
        CHECK_FALSE(bench.editor.editing());
        CHECK(bench.focus() == MenuRow::AircraftAddress);
    }
}

TEST_CASE("menu editor: a clear nobody confirms, or of no address, changes nothing") {
    Bench bench;
    bench.focus_on(MenuRow::AircraftAddress);
    REQUIRE(bench.change() == MenuAction::Moved);
    CHECK(bench.change() == MenuAction::Moved);
    CHECK_FALSE(bench.editor.clearing());
    CHECK_FALSE(bench.editor.editing());

    Bench stored;
    stored.values.settings.flown().aircraft_address = 0x3C6586;
    stored.focus_on(MenuRow::AircraftAddress);
    REQUIRE(stored.change() == MenuAction::Moved);
    type(stored, " ");
    REQUIRE(stored.change() == MenuAction::Moved);
    REQUIRE(stored.editor.clearing());
    CHECK(stored.run(MenuEditor::kIdleReturnHoldMs + 100) == MenuAction::Leave);
    CHECK_FALSE(stored.editor.clearing());
    CHECK(stored.values.settings.flown().aircraft_address == 0x3C6586u);
}

TEST_CASE("menu editor: a clear nobody answers is kept after thirty seconds, and counts down") {
    Bench bench;
    bench.values.settings.flown().aircraft_address = 0x3C6586;
    bench.focus_on(MenuRow::AircraftAddress);
    REQUIRE(bench.change() == MenuAction::Moved);
    type(bench, " ");
    REQUIRE(bench.change() == MenuAction::Moved);
    REQUIRE(bench.editor.clearing());
    CHECK(bench.editor.clear_seconds_left(bench.now_ms) == 30);

    CHECK(bench.run(kAskCeilingMs - 1000) == MenuAction::None);
    CHECK(bench.editor.clearing());
    CHECK(bench.editor.clear_seconds_left(bench.now_ms) == 1);
    CHECK(bench.run(1000) == MenuAction::Moved);
    CHECK_FALSE(bench.editor.clearing());
    CHECK(bench.editor.active());
    CHECK(bench.values.settings.flown().aircraft_address == 0x3C6586u);
}

TEST_CASE("menu editor: the focus only ever advances, and walks out of the menu") {
    Bench bench;
    for (int i = 1; i < bench.rows(); i++) {
        CHECK(bench.move() == MenuAction::Moved);
        CHECK(bench.focus() == menu_for(Page::Radar).rows[i]);
    }
    REQUIRE(bench.focus() == MenuRow::Setup);

    CHECK(bench.move() == MenuAction::Leave);
    CHECK_FALSE(bench.editor.active());

    bench.editor.enter(Page::Radar, bench.now_ms);
    CHECK(bench.focus() == MenuRow::Light);
    CHECK(bench.editor.active());
}

TEST_CASE("menu editor: moving the focus over a row is not editing it") {
    Bench bench;
    const go::Settings before = bench.values.settings;
    const int range_before = bench.values.settings.range_step;
    for (int i = 0; i < bench.rows(); i++) bench.move();
    CHECK_FALSE(bench.editor.active());
    CHECK(before.flown().aircraft_type == bench.values.settings.flown().aircraft_type);
    CHECK(before.alarm == bench.values.settings.alarm);
    CHECK(before.units == bench.values.settings.units);
    CHECK(range_before == bench.values.settings.range_step);
}

TEST_CASE("menu editor: aircraft type walks the categories that name an aircraft" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::AircraftType);
    REQUIRE(bench.values.settings.flown().aircraft_type == go::kAircraftTypeLight);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.flown().aircraft_type == 2);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.flown().aircraft_type == 3);
    CHECK(bench.focus() == MenuRow::AircraftType);

    for (int i = 0; i < kNamedAircraftTypes; i++) {
        CHECK(named_aircraft_type(bench.values.settings.flown().aircraft_type));
        CHECK(aircraft_type_name(bench.values.settings.flown().aircraft_type)[0] != 0);
        CHECK(go::validate(bench.values.settings) == Status::Ok);
        bench.change();
    }
    CHECK(bench.values.settings.flown().aircraft_type == 3);
}

TEST_CASE("menu editor: the alarm steps down from loud through soft and visual to off, and round" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::Alarm);
    REQUIRE(bench.values.settings.alarm == go::Alarm::Loud);

    char value[kMenuValueBytes];
    for (const char* shown : {"SOFT", "VISUAL", "OFF", "LOUD"}) {
        bench.change();
        CHECK(go::validate(bench.values.settings) == Status::Ok);
        menu_row_value(value, MenuRow::Alarm, bench.values);
        CHECK(std::string(value) == shown);
    }
    CHECK(bench.values.settings.alarm == go::Alarm::Loud);
}

TEST_CASE("menu editor: a Go that cannot sound toggles its alarm between visual and off") {
    Bench bench;
    bench.values.sounds = false;
    bench.focus_on(MenuRow::Alarm);

    char value[kMenuValueBytes];
    menu_row_value(value, MenuRow::Alarm, bench.values);
    CHECK(std::string(value) == "VISUAL");
    bench.change();
    CHECK(bench.values.settings.alarm == go::Alarm::Off);
    bench.change();
    CHECK(bench.values.settings.alarm == go::Alarm::Visual);
    menu_row_value(value, MenuRow::Alarm, bench.values);
    CHECK(std::string(value) == "VISUAL");
}

TEST_CASE("menu editor: a paired Go that cannot sound steps BRAVO LOUD, BRAVO SOFT, VISUAL, OFF") {
    Bench bench;
    bench.values.sounds = false;
    bench.values.settings.bravo = events::BluetoothAddress{1, {0x2A, 0x3F, 0x11, 0x22, 0x33, 0xC4}};
    bench.values.settings.alarm = go::Alarm::Visual;
    bench.focus_on(MenuRow::Alarm);

    char value[kMenuValueBytes];
    for (const char* shown : {"OFF", "BRAVO LOUD", "BRAVO SOFT", "VISUAL"}) {
        bench.change();
        CHECK(go::validate(bench.values.settings) == Status::Ok);
        menu_row_value(value, MenuRow::Alarm, bench.values);
        CHECK(std::string(value) == shown);
    }
    CHECK(bench.values.settings.alarm == go::Alarm::Visual);

    bench.values.settings.alarm = go::Alarm::Loud;
    bench.values.settings.bravo = events::BluetoothAddress{};
    menu_row_value(value, MenuRow::Alarm, bench.values);
    CHECK(std::string(value) == "VISUAL");
}

TEST_CASE("menu editor: the ring is a range a thumb can step, and the cycle closes") {
    Bench bench;
    bench.focus_on(MenuRow::Range);
    REQUIRE(bench.values.settings.range_step == kDefaultRangeStep);
    REQUIRE(range_value(bench.values.settings.range_step, Units::Nautical) == 4);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(range_value(bench.values.settings.range_step, Units::Nautical) == 8);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(range_value(bench.values.settings.range_step, Units::Nautical) == 1);

    for (int i = 0; i < kRangeStepCount; i++) {
        CHECK(bench.values.settings.range_step >= 0);
        CHECK(bench.values.settings.range_step < kRangeStepCount);
        bench.change();
    }
    CHECK(range_value(bench.values.settings.range_step, Units::Nautical) == 1);

    CHECK(next_range_step(37) == (kDefaultRangeStep + 1) % kRangeStepCount);
}

TEST_CASE("menu editor: the plot starts on all, and one press each way flips it to scale" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::Plot);
    REQUIRE(bench.values.settings.plot == RadarPlot::All);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.plot == RadarPlot::ToScale);
    CHECK(go::validate(bench.values.settings) == Status::Ok);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.plot == RadarPlot::All);
}

TEST_CASE("menu editor: Mode S starts on, and one press each way turns it off and on" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::ModeS);
    REQUIRE(bench.values.settings.mode_s);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK_FALSE(bench.values.settings.mode_s);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.mode_s);
}

TEST_CASE("menu editor: a value that would not validate is never handed back") {
    Bench bench;
    bench.values.settings.flown().aircraft_type = 200;
    bench.focus_on(MenuRow::Alarm);
    REQUIRE(go::validate(bench.values.settings) != Status::Ok);

    const go::Alarm volume = bench.values.settings.alarm;
    CHECK(bench.change() == MenuAction::None);
    CHECK(bench.values.settings.alarm == volume);
    CHECK(bench.values.settings.flown().aircraft_type == 200);
}

TEST_CASE("menu editor: a menu nobody is pressing hands the traffic picture back") {
    Bench bench;
    bench.move();
    REQUIRE(bench.editor.active());

    CHECK(bench.run(MenuEditor::kIdleReturnHoldMs - 1000) == MenuAction::None);
    CHECK(bench.editor.active());
    CHECK(bench.run(2000) == MenuAction::Leave);
    CHECK_FALSE(bench.editor.active());

    bench.editor.enter(Page::Radar, bench.now_ms);
    bench.focus_on(MenuRow::AircraftType);
    for (int i = 0; i < 3; i++) {
        bench.run(MenuEditor::kIdleReturnHoldMs - 5000);
        bench.editor.button(bench.now_ms);
        bench.run(100);
        bench.run(MenuEditor::kIdleReturnHoldMs - 5000);
        bench.editor.pad(bench.now_ms);
        bench.run(100);
    }
    CHECK(bench.editor.active());
}

TEST_CASE("menu editor: power starts on the button, and one press each way hands it to the cable" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.focus_on(MenuRow::Power);
    REQUIRE(bench.values.settings.power_switch == power::Switch::Button);

    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.power_switch == power::Switch::Cable);
    CHECK(go::validate(bench.values.settings) == Status::Ok);
    CHECK(bench.change() == MenuAction::Changed);
    CHECK(bench.values.settings.power_switch == power::Switch::Button);
}
