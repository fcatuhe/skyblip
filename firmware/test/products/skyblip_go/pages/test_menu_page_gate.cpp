#include <string>

#include "core/timing/durable_write.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/confirm_glass.h"
#include "test/support/menu_rig.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

void on_ground(Rig& rig) {
    push_fix(rig, 0, 0);
    rig.run_for(200);
}

void airborne(Rig& rig) {
    for (int i = 0; i < 14; i++) {
        push_fix(rig, 50000, 1200);
        rig.run_for(500);
    }
}

void hold_button(Rig& rig, uint32_t held_ms, bool down = true) {
    rig.platform.board_gpio().button_down = down;
    const uint32_t until = rig.now_ms + held_ms;
    for (; rig.now_ms <= until; rig.now_ms += 50) {
        rig.platform.clock().set_milliseconds(rig.now_ms);
        rig.product.run_pass(rig.now_ms);
    }
}

}

TEST_CASE("product: a prompt takes the page, and the taps already in flight cannot answer it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    on_ground(rig);
    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);
    const go::Alarm volume = rig.settings().alarm;

    rig.send("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    rig.run_for(300);
    REQUIRE(rig.product.screen().prompt() == common::Pending::Dfu);

    for (int i = 0; i < 6; i++) {
        rig.press();
        CHECK_FALSE(rig.product.config_link().config().upload_allowed());
    }
    rig.run_for(200);
    CHECK(rig.product.config_link().config().pending() == common::Pending::Dfu);
    CHECK_FALSE(rig.product.config_link().config().upload_allowed());
    CHECK(rig.settings().alarm == volume);

    rig.run_for(4000);
    go::ConfirmSnapshot expect;
    expect.title = common::pending_title(common::Pending::Dfu);
    expect.detail = "INSTALL 0.2.0+15 FROM THE PHONE";
    expect.seconds_left = seconds_left_on(rig.product.screen().framebuffer());
    CHECK(expect.seconds_left > 0);
    go::Glass prompt_page;
    go::draw_confirm(prompt_page, expect);
    CHECK(std::memcmp(rig.product.screen().framebuffer().data(), prompt_page.data(),
                      go::Glass::kBytes) == 0);
    CHECK(rig.platform.chips().epd.framebuffer().count_black() == prompt_page.count_black());

    rig.press();
    rig.press();
    rig.run_for(200);
    CHECK(rig.product.config_link().config().upload_allowed());

    CHECK(rig.product.screen().mode() == go::Mode::Menu);
    CHECK(rig.product.screen().editor().focus() == go::MenuRow::Light);
}

TEST_CASE("product: a press while the panel still draws the prompt cannot answer it") {
    constexpr uint32_t kStepMs = 10;
    constexpr int kWholeGlass = parts::Ssd1681::kGlassWidth * parts::Ssd1681::kGlassHeight;
    int answered = 0;
    for (uint32_t press_after_ms = 20; press_after_ms <= 2000; press_after_ms += 20) {
        CAPTURE(press_after_ms);
        Rig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.now_ms = 100;
        on_ground(rig);
        rig.run_for(2000);
        const models::Ssd1681& epd = rig.platform.chips().epd;
        int presents = epd.present_count;
        bool prompt_drawn = false;
        bool readable = false;

        rig.send("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
        for (uint32_t waited = 0; waited < press_after_ms; waited += kStepMs) {
            rig.run_for(kStepMs, kStepMs);
            if (!prompt_drawn && epd.present_count != presents) {
                presents = epd.present_count;
                prompt_drawn = rig.product.screen().prompt() == common::Pending::Dfu &&
                               epd.framebuffer().count_black() < kWholeGlass;
            }
            readable = readable || (prompt_drawn && !epd.refreshing());
        }
        REQUIRE(rig.product.screen().prompt() == common::Pending::Dfu);

        rig.press();
        rig.run_for(200);
        const bool accepted = rig.product.config_link().config().upload_allowed();
        if (!readable) CHECK_FALSE(accepted);
        if (accepted) answered++;
    }
    CHECK(answered > 0);
}

// A hot panel holds the prompt back past any settle delay counted from the request.
TEST_CASE("product: a prompt a hot panel held back cannot be answered while it draws") {
    constexpr ports::Capabilities kWithDie = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) |
        static_cast<uint32_t>(ports::Capability::DieTemperature));
    constexpr uint32_t kStepMs = 10;
    int answered = 0;
    for (uint32_t press_after_ms = 0; press_after_ms <= 1600; press_after_ms += 20) {
        CAPTURE(press_after_ms);
        Rig rig{kWithDie};
        rig.platform.die_temperature().hold(go::ScreenService::kRefreshCeilingDeciCelsius + 1);
        REQUIRE(rig.setup() == Status::Ok);
        rig.now_ms = 100;
        on_ground(rig);
        const models::Ssd1681& epd = rig.platform.chips().epd;
        const int held_presents = epd.present_count;

        rig.send("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
        rig.run_for(2000);
        REQUIRE(rig.product.screen().prompt() == common::Pending::Dfu);
        REQUIRE(epd.present_count == held_presents);

        rig.platform.die_temperature().hold(go::ScreenService::kRefreshCeilingDeciCelsius);
        for (uint32_t waited = 0; epd.present_count == held_presents; waited += kStepMs) {
            REQUIRE(waited < common::kPromptCeilingMs);
            rig.run_for(kStepMs, kStepMs);
        }
        REQUIRE(epd.refreshing());
        bool readable = false;
        for (uint32_t waited = 0; waited < press_after_ms; waited += kStepMs) {
            rig.run_for(kStepMs, kStepMs);
            readable = readable || !epd.refreshing();
        }
        REQUIRE(rig.product.screen().prompt() == common::Pending::Dfu);

        rig.press();
        rig.run_for(200);
        const bool accepted = rig.product.config_link().config().upload_allowed();
        if (!readable) CHECK_FALSE(accepted);
        if (accepted) answered++;
    }
    CHECK(answered > 0);
}

TEST_CASE("product: a long press in the middle of an edit still switches the device off") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);
    const go::Alarm volume = rig.settings().alarm;

    hold_button(rig, power::kLongPressHoldMs + 300);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LongPress);
    CHECK(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK_FALSE(rig.product.screen().powered());

    CHECK(rig.settings().alarm == volume);
    go::Settings stored{};
    CHECK_FALSE(stored_settings(rig, stored));
}

TEST_CASE("product: the alarm can be turned up in the air, where a phone is refused" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.settings().alarm = go::Alarm::Soft;
    airborne(rig);
    REQUIRE(rig.product.config_link().config().flight_state() == flight::FlightState::Airborne);

    rig.send("{\"command\":\"set\",\"alarm\":3}");
    rig.run_for(300);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
    CHECK(rig.settings().alarm == go::Alarm::Soft);

    open_menu(rig);
    focus_on(rig, go::MenuRow::Alarm);
    change(rig);
    change(rig);
    change(rig);
    run_past_the_write_settle(rig);
    CHECK(rig.settings().alarm == go::Alarm::Loud);

    go::Settings stored{};
    REQUIRE(stored_settings(rig, stored));
    CHECK(stored.alarm == go::Alarm::Loud);
}
