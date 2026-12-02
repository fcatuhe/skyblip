#include <cstdint>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

namespace {

parts::Ssd1681Glass moving_frame(int frame) {
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    for (int x = 50; x < 150; x++) canvas.set_pixel(x, 100, true);
    canvas.set_pixel(frame % 200, 10, true);
    return canvas;
}

bool previous_is_the_inverse_of_new(const models::Ssd1681& chip) {
    for (size_t i = 0; i < parts::Ssd1681Glass::kBytes; i++)
        if (chip.ram_previous[i] != static_cast<uint8_t>(~chip.ram[i])) return false;
    return true;
}

uint32_t start_on_a_full(parts::Ssd1681& driver, ports::PanelDrive drive) {
    driver.begin();
    driver.set_drive(drive);
    driver.present(moving_frame(0), ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    return 5000;
}

}

TEST_CASE(
    "ssd1681: the held drive keeps the rails up between partials, as SoftRF and the OGN tracker "
    "do") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver, ports::PanelDrive::Held);

    for (int frame = 1; frame <= 3; frame++, now_ms += 1000) {
        driver.present(moving_frame(frame), ports::Refresh::Partial, now_ms);
        CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));
        CHECK_FALSE(chip.last_full);
        CHECK(chip.rails_on);
    }

    driver.power_off();
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: the standard drive takes the rails down after every partial") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    const uint32_t now_ms = start_on_a_full(driver, ports::PanelDrive::Standard);

    driver.present(moving_frame(1), ports::Refresh::Partial, now_ms);
    CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: the re-ink drive drives every pixel to its colour on every partial") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver, ports::PanelDrive::Reink);

    for (int frame = 1; frame <= 3; frame++, now_ms += 1000) {
        driver.present(moving_frame(frame), ports::Refresh::Partial, now_ms);
        CHECK(previous_is_the_inverse_of_new(chip));
        CHECK_FALSE(chip.last_full);
        CHECK_FALSE(chip.rails_on);
        CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));
    }
}

TEST_CASE("ssd1681: a drive changed between refreshes takes effect on the next one") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    const uint32_t now_ms = start_on_a_full(driver, ports::PanelDrive::Held);

    driver.present(moving_frame(1), ports::Refresh::Partial, now_ms);
    CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK(chip.rails_on);

    driver.set_drive(ports::PanelDrive::Standard);
    driver.present(moving_frame(2), ports::Refresh::Partial, now_ms + 1000);
    CHECK(driver.ready(now_ms + 1000 + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK_FALSE(chip.rails_on);
}
