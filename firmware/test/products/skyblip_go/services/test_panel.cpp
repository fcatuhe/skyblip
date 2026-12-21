#include "core/gnss/first_fix.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/self_test.h"
#include "test/support/glass_text.h"
#include "test/support/menu_rig.h"
#include "test/support/product_rig.h"
#include "ui/widgets/wordmark.h"

using namespace skyblip;

TEST_CASE("product: a pad tap switches page, and no swap costs the full waveform" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.screen().page() == go::Page::Radar);

    rig.now_ms = 100;
    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::Nearby);
    CHECK_FALSE(rig.platform.chips().epd.last_full);
    rig.run_for(4000);

    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::SixPack);

    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::GMeter);

    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK(rig.product.screen().mode() == go::Mode::Page);
}

TEST_CASE("product: a still world leaves every picture on the walk alone") {
    for (int page_index = 0; page_index < go::kWalkedPages; page_index++) {
        const go::Page page = static_cast<go::Page>(page_index);
        CAPTURE(page_index);
        Rig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.platform.chips().imu.set_acceleration(1000, 0, 0);
        rig.seconds(gnss::kFirstFixSettleMs / 1000, 0, 300);
        rig.show(page);
        rig.seconds(go::ScreenService::kRedriveAfterChangeMs / 1000 + 5, 0, 300);
        REQUIRE(rig.product.screen().page() == page);

        const uint32_t presented = rig.state().duty.panel_partial_refreshes;
        rig.seconds(60, 0, 300);
        CHECK(rig.state().duty.panel_partial_refreshes == presented);
    }
}

TEST_CASE("product: a page change drives every pixel again once, 10 s later, on a still page") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.chips().imu.set_acceleration(1000, 0, 0);
    rig.seconds(gnss::kFirstFixSettleMs / 1000, 0, 300);
    rig.show(go::Page::SixPack);
    rig.seconds(1, 0, 300);
    const uint32_t shown = rig.state().duty.panel_partial_refreshes;

    rig.seconds(go::ScreenService::kRedriveAfterChangeMs / 1000 - 2, 0, 300);
    CHECK(rig.state().duty.panel_partial_refreshes == shown);
    rig.seconds(4, 0, 300);
    CHECK(rig.state().duty.panel_partial_refreshes == shown + 1);
    const models::Ssd1681& chip = rig.platform.chips().epd;
    for (size_t i = 0; i < chip.ram.size(); i++)
        REQUIRE(chip.ram_previous[i] == static_cast<uint8_t>(~chip.ram[i]));

    rig.seconds(60, 0, 300);
    CHECK(rig.state().duty.panel_partial_refreshes == shown + 1);
}

TEST_CASE("product: a ball that never stops is presented once a second, never faster") {
    constexpr uint32_t kStepMs = 50;
    constexpr uint32_t kSwingMs = 200;
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.chips().imu.set_acceleration(1000, 0, 0);
    rig.run_for(4000);
    rig.show(go::Page::SixPack);
    rig.run_for(3000);

    uint32_t presents = 0;
    uint32_t last_present_ms = 0;
    uint32_t seen = rig.state().duty.panel_partial_refreshes;
    for (const uint32_t end = rig.now_ms + 10000; rig.now_ms <= end; rig.now_ms += kStepMs) {
        const bool left = (rig.now_ms / kSwingMs) % 2 == 0;
        rig.platform.chips().imu.set_acceleration(1000, left ? -150 : 150, 0);
        rig.platform.clock().set_milliseconds(rig.now_ms);
        rig.product.run_pass(rig.now_ms);
        if (rig.state().duty.panel_partial_refreshes == seen) continue;
        seen = rig.state().duty.panel_partial_refreshes;
        if (presents > 0) CHECK(rig.now_ms - last_present_ms >= go::ScreenService::kPresentFloorMs);
        last_present_ms = rig.now_ms;
        presents++;
    }
    CHECK(presents >= 5);
    CHECK(presents <= 11);
}

TEST_CASE("product: the pad leaves a page it was sent to for the page that sent it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;

    rig.show(go::Page::RadioLog);
    REQUIRE(rig.product.screen().page() == go::Page::RadioLog);

    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::Nearby);
    rig.tap();
    CHECK(rig.product.screen().page() == go::Page::SixPack);
}

TEST_CASE("product: a long touch comes back to the radar from wherever the pilot is" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.show(go::Page::Status);
    REQUIRE(rig.product.screen().page() == go::Page::Status);

    rig.long_touch();
    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK(rig.product.screen().mode() == go::Mode::Page);

    rig.press();
    REQUIRE(rig.product.screen().mode() == go::Mode::Menu);
    rig.long_touch();
    CHECK(rig.product.screen().mode() == go::Mode::Page);
    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK_FALSE(rig.product.screen().editor().active());
}

TEST_CASE("product: powering the panel down leaves the wordmark on it" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);

    go::Glass expected;
    expected.clear(true);
    ui::draw_wordmark(expected, go::kGlassWidth / 2, go::kGlassHeight / 2);

    rig.product.screen().set_power(false);
    rig.run(1000, 7000);
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK(rig.platform.chips().epd.last_full);
    CHECK(rig.platform.chips().epd.framebuffer().count_black() == expected.count_black());
    CHECK(expected.count_black() > 200);

    rig.run(1000, 4000);
    CHECK(rig.platform.chips().epd.framebuffer().count_black() == expected.count_black());

    int arc_ink = 0;
    for (int y = 66; y < 78; y++)
        for (int x = 100; x < 160; x++) arc_ink += expected.get_pixel(x, y) ? 1 : 0;
    CHECK(arc_ink > 20);
}

TEST_CASE("product: the pad held through the press leaves the glass blank" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;

    rig.platform.board_gpio().pad_down = true;
    rig.platform.board_gpio().button_down = true;
    rig.run_for(power::kLongPressHoldMs + 200);

    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Stow);
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK(rig.platform.chips().epd.last_full);
    CHECK(rig.platform.chips().epd.framebuffer().count_black() == 0);
}

TEST_CASE("product: the front light goes out after the park frame, not before it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.product.screen().set_backlight(ports::Backlight::High);

    rig.product.screen().set_power(false);
    rig.run(1000, 2000);
    CHECK(rig.platform.chips().epd.backlight);
    CHECK(rig.platform.chips().epd.powered);

    rig.run(2000, 8000);
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK_FALSE(rig.platform.chips().epd.backlight);
    CHECK(rig.platform.chips().epd.backlight_permille == 0);
}

TEST_CASE("product: a flat cell takes the front light down with the panel") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    open_menu(rig);
    change(rig);
    REQUIRE(rig.platform.chips().epd.backlight);

    rig.platform.battery().divider_mv = 3100;
    rig.run(rig.now_ms, rig.now_ms + 20000);
    REQUIRE(rig.product.shutdown().reason() == power::ShutdownReason::LowBattery);
    CHECK(rig.product.ready_to_power_off());
    CHECK(reads_in(rig.platform.chips().epd.framebuffer(), "BATTERY EMPTY", 10, 130, 190, 199, 2));
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK_FALSE(rig.platform.chips().epd.backlight);
    CHECK(rig.platform.chips().epd.backlight_permille == 0);
    CHECK(rig.product.screen().backlight() == ports::Backlight::Off);
}

TEST_CASE("product: a park with no frame to push still puts the front light out") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    open_menu(rig);
    change(rig);
    REQUIRE(rig.platform.chips().epd.backlight);

    rig.platform.system_power().supply_warning = true;
    rig.platform.battery().divider_mv = 3100;
    rig.run(rig.now_ms, rig.now_ms + 20000);
    REQUIRE(rig.product.shutdown().reason() == power::ShutdownReason::LowBattery);
    REQUIRE(rig.product.power().cutoff_monitor().supply_warned());
    CHECK(rig.product.ready_to_power_off());
    CHECK_FALSE(
        reads_in(rig.platform.chips().epd.framebuffer(), "BATTERY EMPTY", 0, 0, 200, 199, 2));
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK_FALSE(rig.platform.chips().epd.backlight);
}

TEST_CASE("product: the backlight starts off") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    CHECK(rig.product.screen().backlight() == ports::Backlight::Off);
    CHECK_FALSE(rig.platform.chips().epd.backlight);
    CHECK(rig.platform.chips().epd.backlight_permille == 0);
}

TEST_CASE("product: the unit setting reaches the pages that print one") {
    auto page_ink = [](go::Units units, go::Page page) {
        Rig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.settings().units = units;
        rig.now_ms = 100;
        rig.show(page);
        rig.run(rig.now_ms, rig.now_ms + 3000);
        REQUIRE(rig.product.screen().page() == page);
        return rig.product.screen().framebuffer().count_black();
    };

    CHECK(page_ink(go::Units::Metric, go::Page::SixPack) !=
          page_ink(go::Units::Nautical, go::Page::SixPack));
    CHECK(page_ink(go::Units::Metric, go::Page::Radar) !=
          page_ink(go::Units::Nautical, go::Page::Radar));
}

TEST_CASE("product: an aircraft rolling on the ground says TAXI in the ring, parked says GROUND") {
    auto radar_says = [](const char* word, int32_t speed_mm_s) {
        Rig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.now_ms = 100;
        rig.seconds(20, speed_mm_s, 300);
        REQUIRE(rig.product.screen().page() == go::Page::Radar);
        return reads_in(rig.product.screen().framebuffer(), word, 40, 120, 160, 160, 2);
    };

    CHECK(radar_says("GROUND", 0));
    CHECK(radar_says("TAXI", 3000));
    CHECK_FALSE(radar_says("GROUND", 3000));

    CHECK(radar_says("TAXI", 1500));
    CHECK(radar_says("GROUND", 1250));
}

TEST_CASE("product: a flight that rolls in without stopping reads TAXI on the taxiway") {
    auto reads = [](Rig& rig, const char* word) {
        return reads_in(rig.product.screen().framebuffer(), word, 40, 120, 160, 160, 2);
    };

    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.seconds(20, 0, 300);
    rig.seconds(60, 30000, 800);
    REQUIRE_FALSE(reads(rig, "TAXI"));

    rig.seconds(10, 4000, 300);
    CHECK_FALSE(reads(rig, "TAXI"));

    rig.seconds(5, 4000, 300);
    CHECK(reads(rig, "TAXI"));
    CHECK_FALSE(reads(rig, "GROUND"));
}

TEST_CASE("product: the word holds through the band between a standstill and a taxi") {
    auto reads = [](Rig& rig, const char* word) {
        return reads_in(rig.product.screen().framebuffer(), word, 40, 120, 160, 160, 2);
    };

    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.seconds(20, 0, 300);
    REQUIRE(reads(rig, "GROUND"));

    rig.seconds(5, 1250, 300);
    CHECK(reads(rig, "GROUND"));

    rig.seconds(5, 2000, 300);
    REQUIRE(reads(rig, "TAXI"));

    rig.seconds(5, 1250, 300);
    CHECK(reads(rig, "TAXI"));

    rig.seconds(5, 750, 300);
    CHECK(reads(rig, "GROUND"));
}

TEST_CASE("product: a fix lost in the air says NO FIX over a clock that keeps running" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds(130, 25000, 300);
    REQUIRE(rig.state().flight.running);
    const uint32_t flown = rig.state().flight.seconds;
    REQUIRE(flown >= 2 * 60);

    rig.blind_seconds(90);
    CHECK_FALSE(rig.state().own.fix_valid);
    CHECK(rig.state().flight.running);
    CHECK(rig.state().flight.seconds >= flown + 85);

    const ui::Canvas& glass = rig.product.screen().framebuffer();
    CHECK(reads_in(glass, "NO FIX", 40, 120, 160, 160, 2));
    CHECK(reads_in(glass, "0:03", 0, 176, 60, 198, 2));
}

TEST_CASE("product: the status page carries the device's name and a cell that is low") {
    auto status_ink = [](const char* callsign, uint16_t divider_mv, bool on_cable = false) {
        Rig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.platform.battery().divider_mv = divider_mv;
        rig.platform.battery().external_power = on_cable;
        for (int i = 0; callsign[i] != 0 && i < 9; i++)
            rig.settings().flown().callsign[i] = callsign[i];
        rig.now_ms = 100;
        rig.show(go::Page::Status);
        rig.run(rig.now_ms, rig.now_ms + 8000);
        REQUIRE(rig.product.screen().page() == go::Page::Status);
        return rig.product.screen().framebuffer().count_black();
    };

    const int plain = status_ink("", 4050);
    CHECK(status_ink("D-KXYZ", 4050) > plain);
    const int low = status_ink("", 3450);
    CHECK(low != plain);
    CHECK(status_ink("", 3450, true) != low);
}

TEST_CASE(
    "product: the six-pack reads the barometer's flight level, and dashes once it is silent") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.barometer().chip.set_altitude_mm(1371600);
    rig.now_ms = 100;
    rig.show(go::Page::SixPack);
    rig.run(rig.now_ms, rig.now_ms + 4000);
    rig.now_ms += 4000;
    REQUIRE(rig.product.screen().page() == go::Page::SixPack);
    CHECK(reads_in(rig.product.screen().framebuffer(), "045", 60, 10, 140, 34, 2));
    CHECK(reads_in(rig.product.screen().framebuffer(), "00", 60, 10, 140, 34));

    rig.platform.barometer().fitted = false;
    rig.run(rig.now_ms, rig.now_ms + 4000);
    CHECK(reads_in(rig.product.screen().framebuffer(), "---", 60, 10, 140, 34, 2));
    CHECK_FALSE(reads_in(rig.product.screen().framebuffer(), "045", 60, 10, 140, 34, 2));
}

TEST_CASE("product: the status page marks a low cell when the monitor says so, not before") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv = 3450;
    rig.now_ms = 100;
    rig.show(go::Page::Status);
    REQUIRE(rig.product.screen().page() == go::Page::Status);

    rig.run(rig.now_ms, 2500);
    REQUIRE(rig.state().power.level != power::PowerLevel::Critical);
    const int undecided = rig.product.screen().framebuffer().count_black();

    rig.run(2500, 6000);
    REQUIRE(rig.state().power.level == power::PowerLevel::Critical);
    CHECK(rig.product.screen().framebuffer().count_black() > undecided);
}

TEST_CASE("product: the status page marks a cell charging too hot to be charged") {
    constexpr ports::Capabilities kWithDie = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) |
        static_cast<uint32_t>(ports::Capability::DieTemperature));

    auto charging_at = [](int16_t die_dc) {
        Rig rig{kWithDie};
        REQUIRE(rig.setup() == Status::Ok);
        rig.platform.die_temperature().hold(die_dc);
        rig.platform.battery().divider_mv = 4000;
        rig.platform.battery().external_power = true;
        rig.now_ms = 100;
        rig.show(go::Page::Status);
        rig.run(rig.now_ms, rig.now_ms + 8000);
        REQUIRE(rig.product.screen().page() == go::Page::Status);
        REQUIRE(rig.state().power.battery.charging);
        return rig.product.screen().framebuffer().count_black();
    };

    const int warm = charging_at(250);
    const int hot = charging_at(power::kChargeHotCeilingDeciCelsius + 100);
    const int cold = charging_at(power::kChargeColdFloorDeciCelsius - 100);
    CHECK(hot != warm);
    CHECK(cold != warm);
    CHECK(hot != cold);
}
