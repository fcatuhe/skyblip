#include <cstring>
#include <string>

#include "core/timing/durable_write.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/glass_text.h"
#include "test/support/menu_rig.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

go::Glass expected_page(Rig& rig) {
    go::MenuSnapshot snapshot;
    snapshot.page = rig.product.screen().editor().page();
    snapshot.values.settings = rig.settings();
    snapshot.values.aircraft = rig.settings().flown();
    snapshot.values.light = rig.product.screen().backlight();
    snapshot.focus = rig.product.screen().menu_focus();
    snapshot.focus_index = rig.product.screen().editor().focus_index();
    snapshot.submenu = rig.product.screen().editor().submenu();
    go::Glass canvas;
    go::draw_menu(canvas, snapshot);
    return canvas;
}

bool glass_shows(Rig& rig, const go::Glass& expected) {
    rig.run_for(4000);
    return std::memcmp(rig.product.screen().framebuffer().data(), expected.data(),
                       go::Glass::kBytes) == 0;
}

}

TEST_CASE("product: a press opens the menu of the page a pilot is standing on" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;

    rig.press();
    CHECK(rig.product.screen().mode() == go::Mode::Menu);
    CHECK(rig.product.screen().editor().page() == go::Page::Radar);
    CHECK(rig.product.screen().editor().active());

    REQUIRE(rig.product.screen().menu_focus() == go::MenuRow::Light);
    move(rig);
    CHECK(rig.product.screen().menu_focus() == go::MenuRow::Aircraft);

    focus_on(rig, go::MenuRow::Setup);
    move(rig);
    CHECK(rig.product.screen().mode() == go::Mode::Page);
    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK_FALSE(rig.product.screen().editor().active());

    rig.tap();
    settle(rig);
    REQUIRE(rig.product.screen().page() == go::Page::Nearby);
    rig.press();
    settle(rig);
    CHECK(rig.product.screen().editor().page() == go::Page::Nearby);
    CHECK(rig.product.screen().menu_focus() == go::MenuRow::Status);
}

TEST_CASE("product: presses on the light row step the front light brightness without writing") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    REQUIRE(rig.product.screen().backlight() == ports::Backlight::Off);
    REQUIRE_FALSE(rig.platform.chips().epd.backlight);
    REQUIRE(rig.platform.chips().epd.backlight_permille == 0);

    open_menu(rig);
    const struct {
        ports::Backlight level;
        uint16_t permille;
    } steps[] = {
        {ports::Backlight::Low, parts::Ssd1681::kBacklightLowPermille},
        {ports::Backlight::Medium, parts::Ssd1681::kBacklightMediumPermille},
        {ports::Backlight::High, parts::Ssd1681::kBacklightHighPermille},
        {ports::Backlight::Off, 0},
    };
    for (const auto& step : steps) {
        change(rig);
        CHECK(rig.product.screen().backlight() == step.level);
        CHECK(rig.platform.chips().epd.backlight == (step.permille > 0));
        CHECK(rig.platform.chips().epd.backlight_permille == step.permille);
        CHECK(rig.product.screen().mode() == go::Mode::Menu);
        CHECK(rig.product.screen().menu_focus() == go::MenuRow::Light);
        const go::Glass expected = expected_page(rig);
        CHECK(glass_shows(rig, expected));
    }

    run_past_the_write_settle(rig);
    go::Settings stored{};
    CHECK_FALSE(stored_settings(rig, stored));
}

TEST_CASE("product: a long touch the button joins switches the device off, it opens nothing") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.run_for(500);

    rig.platform.board_gpio().pad_down = true;
    rig.platform.board_gpio().button_down = true;
    rig.run_for(power::kLongPressHoldMs + 400);

    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Stow);
    CHECK(rig.product.screen().mode() == go::Mode::Page);
}

TEST_CASE("product: the self test is a page the nearby menu opens") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.tap();
    settle(rig);
    REQUIRE(rig.product.screen().page() == go::Page::Nearby);
    CHECK(rig.product.board().inventory().i2c_count == 0);

    open_menu(rig);
    CHECK(rig.product.board().inventory().i2c_count > 0);
    focus_on(rig, go::MenuRow::SelfTest);
    change(rig);
    rig.run_for(4000);

    CHECK(rig.product.screen().page() == go::Page::SelfTest);
    CHECK(rig.product.screen().mode() == go::Mode::Page);
    const go::Glass& glass = rig.product.screen().framebuffer();
    CHECK(reads_in(glass, "SX1262 CCA OK", 0, go::self_test_row_y(0), go::kGlassWidth,
                   go::self_test_row_y(1)));
    const std::string receiver =
        std::string("L76K ") + ports::to_string(rig.product.board().gnss().config_stage());
    CHECK(reads_in(glass, receiver.c_str(), 0, go::self_test_row_y(1), go::kGlassWidth,
                   go::self_test_row_y(2)));
    CHECK(std::memcmp(glass.data() + go::self_test_row_y(2) * go::Glass::kStride,
                      rig.self_test_page().data() + go::self_test_row_y(2) * go::Glass::kStride,
                      go::Glass::kBytes - go::self_test_row_y(2) * go::Glass::kStride) == 0);

    rig.tap();
    settle(rig);
    CHECK(rig.product.screen().page() == go::Page::Nearby);
}

TEST_CASE("product: the settings page reaches the glass, drawn from what the device is running") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.settings().flown().aircraft_type = 4;
    open_menu(rig);
    rig.run_for(4000);

    const go::Glass expected = expected_page(rig);
    CHECK(std::memcmp(rig.product.screen().framebuffer().data(), expected.data(),
                      go::Glass::kBytes) == 0);
    CHECK(rig.platform.chips().epd.framebuffer().count_black() == expected.count_black());
    CHECK(expected.count_black() > 200);
}

TEST_CASE("product: the alarm a pilot sets on the glass is the one that survives a boot" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    REQUIRE(rig.settings().alarm == go::Alarm::Loud);

    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);
    change(rig);
    rig.run_for(500);
    CHECK(rig.settings().alarm == go::Alarm::Soft);

    go::Settings stored{};
    REQUIRE(stored_settings(rig, stored));
    CHECK(stored.alarm == go::Alarm::Soft);

    Rig again;
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    REQUIRE(again.platform.key_value().write("settings", blob, count) == Status::Ok);
    REQUIRE(again.setup() == Status::Ok);
    CHECK(again.settings().alarm == go::Alarm::Soft);
}

TEST_CASE("product: the range and the plot a pilot picks on the glass survive a boot") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    REQUIRE(rig.product.screen().range_step() == go::kDefaultRangeStep);
    REQUIRE(rig.settings().plot == go::RadarPlot::All);

    open_menu(rig);
    focus_on(rig, go::MenuRow::Range);
    change(rig);
    focus_on(rig, go::MenuRow::Plot);
    change(rig);
    rig.run_for(500);

    go::Settings stored{};
    REQUIRE(stored_settings(rig, stored));
    CHECK(int(stored.range_step) == go::kDefaultRangeStep + 1);
    CHECK(stored.plot == go::RadarPlot::ToScale);

    Rig again;
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    REQUIRE(again.platform.key_value().write("settings", blob, count) == Status::Ok);
    REQUIRE(again.setup() == Status::Ok);
    CHECK(again.product.screen().range_step() == go::kDefaultRangeStep + 1);
    CHECK(again.settings().plot == go::RadarPlot::ToScale);
}

TEST_CASE("product: the aircraft type set on the glass is the one that goes on the air" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    REQUIRE(rig.settings().flown().aircraft_type == go::kAircraftTypeLight);

    open_menu(rig);
    focus_on(rig, go::MenuRow::AircraftType);
    change(rig);
    change(rig);
    run_past_the_write_settle(rig);
    CHECK(rig.settings().flown().aircraft_type == 3);

    go::Settings stored{};
    REQUIRE(stored_settings(rig, stored));
    CHECK(stored.flown().aircraft_type == 3);

    push_fix(rig, 25000, 500);
    rig.run(rig.now_ms, rig.now_ms + 1000);
    CHECK(rig.state().own.aircraft_category == 3);
}

TEST_CASE("product: a callsign typed on the glass is stored and put on the air" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    REQUIRE(rig.settings().flown().callsign[0] == 0);

    open_menu(rig);
    focus_on(rig, go::MenuRow::Callsign);
    change(rig);
    REQUIRE(rig.product.screen().editor().editing());

    const char* wanted = "F-J";
    for (int at = 0; at < 3; at++) {
        while (rig.product.screen().editor().text()[at] != wanted[at]) move(rig);
        change(rig);
    }
    for (int at = 3; at < go::kCallsignCharacters; at++) change(rig);
    CHECK_FALSE(rig.product.screen().editor().editing());

    run_past_the_write_settle(rig);
    CHECK(std::string(rig.settings().flown().callsign) == "F-J");

    go::Settings stored{};
    REQUIRE(stored_settings(rig, stored));
    CHECK(std::string(stored.flown().callsign) == "F-J");
}

TEST_CASE(
    "product: an aircraft address typed on the glass is stored, drawn, and cleared only when "
    "confirmed") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    REQUIRE(rig.settings().flown().aircraft_address == go::kAircraftAddressUnset);

    open_menu(rig);
    focus_on(rig, go::MenuRow::AircraftAddress);
    change(rig);
    REQUIRE(rig.product.screen().editor().editing());
    CHECK(rig.product.screen().editor().field() == go::MenuRow::AircraftAddress);

    const char* wanted = "3C6586";
    for (int at = 0; at < go::kAircraftAddressCharacters; at++) {
        while (rig.product.screen().editor().text()[at] != wanted[at]) move(rig);
        if (at == 2) {
            go::CallsignSnapshot field;
            field.title = "ADS-B";
            field.text = "3C6   ";
            field.cursor = 2;
            go::Glass expected;
            go::draw_callsign(expected, field);
            CHECK(glass_shows(rig, expected));
        }
        change(rig);
    }
    CHECK_FALSE(rig.product.screen().editor().editing());
    run_past_the_write_settle(rig);
    CHECK(rig.settings().flown().aircraft_address == 0x3C6586u);
    go::Settings stored{};
    REQUIRE(stored_settings(rig, stored));
    CHECK(stored.flown().aircraft_address == 0x3C6586u);

    change(rig);
    REQUIRE(rig.product.screen().editor().editing());
    while (rig.product.screen().editor().text()[0] != ' ') move(rig);
    change(rig);
    REQUIRE(rig.product.screen().editor().clearing());
    rig.run_for(4000);
    bool shown = false;
    for (uint32_t seconds = 1; seconds <= go::kAskCeilingMs / 1000 && !shown; seconds++) {
        go::ClearSnapshot clear;
        clear.title = "ADS-B";
        clear.text = "3C6586";
        clear.seconds_left = seconds;
        go::Glass asked;
        go::draw_clear(asked, clear);
        shown = std::memcmp(rig.product.screen().framebuffer().data(), asked.data(),
                            go::Glass::kBytes) == 0;
    }
    CHECK(shown);

    change(rig);
    CHECK_FALSE(rig.product.screen().editor().editing());
    run_past_the_write_settle(rig);
    CHECK(rig.settings().flown().aircraft_address == go::kAircraftAddressUnset);
    REQUIRE(stored_settings(rig, stored));
    CHECK(stored.flown().aircraft_address == go::kAircraftAddressUnset);
}

TEST_CASE("product: walking the rows without changing one writes nothing at all") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    const go::Settings before = rig.settings();

    open_menu(rig);
    for (int i = 0; i < go::menu_for(go::Page::Radar).row_count; i++) move(rig);

    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK_FALSE(rig.product.screen().editor().active());
    CHECK(rig.settings().flown().aircraft_type == before.flown().aircraft_type);
    CHECK(rig.settings().alarm == before.alarm);

    go::Settings stored{};
    CHECK_FALSE(stored_settings(rig, stored));

    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::Nearby);
}

TEST_CASE("product: a page nobody presses gives the traffic picture back on its own" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);

    rig.run_for(go::MenuEditor::kIdleReturnHoldMs + 2000);
    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK_FALSE(rig.product.screen().editor().active());
}

TEST_CASE("product: the pad walks out of a menu onto the page that opened it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;

    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);
    move(rig);
    CHECK(rig.product.screen().page() == go::Page::Radar);
}

TEST_CASE("product: an invalid setting is never written by the page that could not fix it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.settings().flown().aircraft_type = 200;
    REQUIRE(go::validate(rig.settings()) != Status::Ok);

    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);
    change(rig);
    change(rig);
    rig.run(rig.now_ms, rig.now_ms + 500);

    CHECK(rig.settings().alarm == go::Alarm::Loud);
    go::Settings stored{};
    CHECK_FALSE(stored_settings(rig, stored));
}

TEST_CASE("product: a screen change wipes the glass, and no keypress asks for a full") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.run(rig.now_ms, rig.now_ms + 3000);
    rig.now_ms += 3000;
    REQUIRE_FALSE(rig.platform.chips().epd.last_full);

    open_menu(rig);
    rig.run_for(4000);
    CHECK_FALSE(rig.platform.chips().epd.last_full);
    CHECK(rig.platform.chips().epd.present_count >= 3);

    focus_on(rig, go::MenuRow::Alarm);
    change(rig);
    change(rig);
    rig.run_for(2000);
    CHECK_FALSE(rig.platform.chips().epd.last_full);

    focus_on(rig, go::MenuRow::Alarm);
    move(rig);
    REQUIRE(rig.product.screen().page() == go::Page::Radar);
    rig.run(rig.now_ms, rig.now_ms + 4000);
    CHECK_FALSE(rig.platform.chips().epd.last_full);
}

TEST_CASE("product: every page the pad does not walk is opened by a row that names it") {
    for (int i = go::kWalkedPages; i < go::kPageCount; i++) {
        const go::Page page = static_cast<go::Page>(i);
        if (go::page_title(page)[0] == 0) continue;
        CHECK(go::walked(go::menu_owner(page)));
        CHECK(Rig::row_for(page) != go::MenuRow::kCount);
        CHECK(go::page_after(page) == go::menu_owner(page));
    }
}
