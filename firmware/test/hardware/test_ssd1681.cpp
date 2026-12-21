#include <string>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

namespace {

bool ram_black(const models::Ssd1681& chip, int source, int gate) {
    const size_t byte = size_t(gate) * parts::Ssd1681Glass::kStride + size_t(source >> 3);
    return byte < chip.ram.size() && (chip.ram[byte] & (0x80 >> (source & 7))) == 0;
}

}

TEST_CASE("ssd1681: begin() runs the SSD1681 init sequence and resets the panel") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    CHECK(chip.reset_pulses >= 1);
    CHECK(chip.saw_command(0x12));
    CHECK(chip.saw_command(0x01));
    CHECK(chip.saw_command(0x11));
    CHECK(chip.saw_command(0x3C));
    CHECK(chip.saw_command(0x18));
}

TEST_CASE("ssd1681: RES# is held low for the vendor's 10 ms, at begin and at every wake") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    CHECK(chip.reset_low_us >= 10000);
    CHECK(chip.short_resets == 0);

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    driver.power_off();
    REQUIRE_FALSE(chip.powered);

    chip.reset_low_us = 0;
    driver.present(canvas, ports::Refresh::Partial, 5000);
    CHECK(chip.reset_low_us >= 10000);
    CHECK(chip.powered);
    CHECK(chip.short_resets == 0);
}

TEST_CASE("ssd1681: a RES# pulse one microsecond under 10 ms leaves a sleeping panel asleep") {
    models::Ssd1681 chip;
    const uint8_t deep_sleep = 0x10;
    chip.set(chip.dc_pin, false);
    chip.transfer(&deep_sleep, nullptr, 1);
    REQUIRE_FALSE(chip.powered);

    chip.set(chip.reset_pin, false);
    chip.wait_at_least_us(9999);
    chip.set(chip.reset_pin, true);
    CHECK_FALSE(chip.powered);
    CHECK(chip.short_resets == 1);

    chip.set(chip.reset_pin, false);
    chip.wait_at_least_us(10000);
    chip.set(chip.reset_pin, true);
    CHECK(chip.powered);
    CHECK(chip.reset_pulses == 1);
}

TEST_CASE("ssd1681: present() writes a full framebuffer with correct black/white polarity" *
          doctest::test_suite("main")) {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    driver.present(canvas, ports::Refresh::Full, 0);

    CHECK(chip.ram.size() == parts::Ssd1681Glass::kBytes);
    bool all_ff = true;
    for (uint8_t byte : chip.ram)
        if (byte != 0xFF) all_ff = false;
    CHECK(all_ff);
    CHECK(chip.saw_command(0x24));
    CHECK(chip.saw_command(0x20));
}

TEST_CASE("ssd1681: a black pixel flips the corresponding RAM bit to 0") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.set_pixel(0, 0, true);
    driver.present(canvas, ports::Refresh::Full, 0);

    CHECK(chip.ram[0] != 0xFF);
}

TEST_CASE("ssd1681: an unturned glass takes framebuffer rows as gate lines") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.set_pixel(0, 0, true);
    canvas.set_pixel(199, 0, true);
    canvas.set_pixel(3, 8, true);
    driver.present(canvas, ports::Refresh::Full, 0);

    REQUIRE(chip.ram.size() == parts::Ssd1681Glass::kBytes);
    CHECK(ram_black(chip, 0, 0));
    CHECK(ram_black(chip, 199, 0));
    CHECK(ram_black(chip, 3, 8));
    CHECK_FALSE(ram_black(chip, 0, 199));
}

TEST_CASE("ssd1681: a glass turned 270 degrees takes framebuffer columns as gate lines" *
          doctest::test_suite("main")) {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = turned_driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.set_pixel(0, 0, true);
    canvas.set_pixel(199, 0, true);
    canvas.set_pixel(3, 8, true);
    driver.present(canvas, ports::Refresh::Full, 0);

    REQUIRE(chip.ram.size() == parts::Ssd1681Glass::kBytes);
    CHECK(ram_black(chip, 0, 199));
    CHECK(ram_black(chip, 0, 0));
    CHECK(ram_black(chip, 8, 196));
    CHECK_FALSE(ram_black(chip, 199, 0));
}

TEST_CASE("ssd1681: a turned glass writes the same count of black pixels it was handed") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = turned_driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    for (int i = 0; i < 200; i++) canvas.set_pixel(i, i / 2, true);
    driver.present(canvas, ports::Refresh::Full, 0);

    int black = 0;
    for (int gate = 0; gate < parts::Ssd1681::kGlassHeight; gate++)
        for (int source = 0; source < parts::Ssd1681::kGlassWidth; source++)
            if (ram_black(chip, source, gate)) black++;
    CHECK(black == canvas.count_black());
}

TEST_CASE("ssd1681: the five IDs shipped in T-Echos are told apart") {
    CHECK(parts::identify_panel(parts::panels::kGdeh0154D67Syx1942) ==
          parts::Panel::Gdeh0154D67Syx1942);
    CHECK(parts::identify_panel(parts::panels::kGdeh0154D67Syx2118) ==
          parts::Panel::Gdeh0154D67Syx2118);
    CHECK(parts::identify_panel(parts::panels::kGdeh0154D67Syx2129) ==
          parts::Panel::Gdeh0154D67Syx2129);
    CHECK(parts::identify_panel(parts::panels::kDepg0150Bn) == parts::Panel::Depg0150Bn);
    CHECK(parts::identify_panel(parts::panels::kGdep015Oc1) == parts::Panel::Gdep015Oc1);
    CHECK(parts::identify_panel(parts::panels::kElecrowM1) == parts::Panel::ElecrowM1);
}

TEST_CASE(
    "ssd1681: a panel signed CA FE in 0x2E is the cafe lot whatever its other bytes, and it alone "
    "fades unpowered") {
    const parts::PanelId go_plus_9{
        {0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00},
        {0xCA, 0xFE, 0x00, 0x16, 0x81, 0x00, 0x67, 0x01, 0x00, 0x8E},
        true};
    const parts::PanelId go_plus_10{
        {0x00, 0x08, 0x04, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00},
        {0xCA, 0xFE, 0x00, 0x16, 0x81, 0x02, 0x13, 0x01, 0x00, 0x6E},
        true};
    CHECK(parts::identify_panel(go_plus_9) == parts::Panel::Cafe);
    CHECK(parts::identify_panel(go_plus_10) == parts::Panel::Cafe);
    CHECK(std::string(parts::panel_name(parts::Panel::Cafe)) == "CAFE");

    CHECK(parts::fades_unpowered(parts::Panel::Cafe));
    CHECK_FALSE(parts::fades_unpowered(parts::Panel::Unlisted));
    CHECK_FALSE(parts::fades_unpowered(parts::Panel::Unknown));
    CHECK_FALSE(parts::fades_unpowered(parts::Panel::Gdeh0154D67Syx2118));
}

TEST_CASE("ssd1681: 2118 and 2129 are the same in 0x2D and only 0x2E separates them") {
    for (int i = 0; i < parts::kPanelIdBytes2d; i++)
        CHECK(parts::panels::kGdeh0154D67Syx2118.register_2d[i] ==
              parts::panels::kGdeh0154D67Syx2129.register_2d[i]);

    bool register_2e_differs = false;
    for (int i = 0; i < parts::kPanelIdBytes2e; i++)
        if (parts::panels::kGdeh0154D67Syx2118.register_2e[i] !=
            parts::panels::kGdeh0154D67Syx2129.register_2e[i])
            register_2e_differs = true;
    CHECK(register_2e_differs);
}

TEST_CASE("ssd1681: an ID nobody has recorded is unlisted, and an unread one is neither") {
    parts::PanelId unrecorded{};
    unrecorded.valid = true;
    unrecorded.register_2d[0] = 0x12;
    unrecorded.register_2e[3] = 0x34;
    CHECK(parts::identify_panel(unrecorded) == parts::Panel::Unlisted);

    parts::PanelId never_taken{};
    CHECK(parts::identify_panel(never_taken) == parts::Panel::Unknown);
    parts::PanelId zeroes = parts::panels::kDepg0150Bn;
    zeroes.valid = false;
    CHECK(parts::identify_panel(zeroes) == parts::Panel::Unknown);
}

TEST_CASE("ssd1681: the identity is a name the self-test page can print") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    CHECK(std::string(driver.panel_name()) == "NO ID");

    driver.adopt(parts::panels::kDepg0150Bn);
    CHECK(std::string(driver.panel_name()) == "DEPG0150");

    for (int i = 0; i <= int(parts::Panel::Cafe); i++) {
        const char* name = parts::panel_name(static_cast<parts::Panel>(i));
        CHECK(std::string(name).size() <= 8);
    }
}

TEST_CASE("ssd1681: a canvas that is not this glass never reaches the panel") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    ui::Bitmap<128, 64> other;
    other.clear(false);
    const int presents = chip.present_count;
    driver.present(other, ports::Refresh::Full, 0);

    CHECK_FALSE(parts::Ssd1681::drives(other));
    CHECK(chip.present_count == presents);
}

TEST_CASE("ssd1681: the front light steps across its PWM duties from off to high") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver(chip, chip, chip, chip, chip.dc_pin, chip.reset_pin, chip.busy_pin,
                          &chip);

    driver.set_backlight(ports::Backlight::Low);
    CHECK(chip.backlight);
    CHECK(chip.backlight_permille == parts::Ssd1681::kBacklightLowPermille);

    driver.set_backlight(ports::Backlight::Medium);
    CHECK(chip.backlight);
    CHECK(chip.backlight_permille == parts::Ssd1681::kBacklightMediumPermille);

    driver.set_backlight(ports::Backlight::High);
    CHECK(chip.backlight);
    CHECK(chip.backlight_permille == parts::Ssd1681::kBacklightHighPermille);

    driver.set_backlight(ports::Backlight::Off);
    CHECK_FALSE(chip.backlight);
    CHECK(chip.backlight_permille == 0);
}
