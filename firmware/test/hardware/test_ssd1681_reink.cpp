#include <algorithm>
#include <vector>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

namespace {

constexpr parts::BottomLeftCorner kCorner{27, 160};

parts::Ssd1681Glass counted_frame(int counter) {
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.rectangle(40, 40, 80, 80, true, true);
    canvas.set_pixel(130 + counter % 60, 60, true);
    return canvas;
}

constexpr parts::PanelId kFadingLot{
    {0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00},
    {0xCA, 0xFE, 0x00, 0x16, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00},
    true};

parts::Ssd1681 fading_driver(models::Ssd1681& chip) {
    parts::Ssd1681 driver = driver_for(chip);
    driver.adopt(kFadingLot);
    driver.begin();
    return driver;
}

parts::Ssd1681 painted_driver(models::Ssd1681& chip) {
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(counted_frame(0), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
    return driver;
}

}

TEST_CASE(
    "ssd1681: a bench re-ink writes the inverted frame into the previous bank and the frame into "
    "the current one, on the product's stock partial sequence") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = painted_driver(chip);
    driver.prepare_drive(parts::BenchDrive::Reink, kCorner, 2000);

    driver.present_drive(counted_frame(1), parts::BenchDrive::Reink, true, 3000);

    CHECK(chip.inverted_displays.back());
    CHECK(chip.sequences.back() == 0xFF);
    CHECK(chip.framebuffer().get_pixel(131, 60));
    CHECK(chip.framebuffer().get_pixel(60, 60));
}

TEST_CASE(
    "ssd1681: a bench partial that is no re-ink keeps the last frame in the previous bank, as the "
    "other drives do") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = painted_driver(chip);
    driver.prepare_drive(parts::BenchDrive::Reink5, kCorner, 2000);

    driver.present_drive(counted_frame(1), parts::BenchDrive::Reink5, false, 3000);
    CHECK_FALSE(chip.inverted_displays.back());
    CHECK(chip.ram_previous != chip.ram);

    driver.present_drive(counted_frame(2), parts::BenchDrive::Reink5, true, 4000);
    CHECK(chip.inverted_displays.back());
    CHECK(chip.sequences.back() == 0xFF);
}

TEST_CASE(
    "ssd1681: bench re-inks leave the product's count alone, so its next re-ink still comes on "
    "the 60th partial after its full refresh") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = painted_driver(chip);
    uint32_t now_ms = 2000;
    for (int partial = 1; partial <= 30; partial++, now_ms += 1000)
        driver.present(counted_frame(partial), ports::Refresh::Partial, now_ms);

    driver.prepare_drive(parts::BenchDrive::Reink, kCorner, now_ms);
    for (int partial = 1; partial <= 20; partial++, now_ms += 1000)
        driver.present_drive(counted_frame(100 + partial), parts::BenchDrive::Reink, true, now_ms);
    driver.finish_drive(parts::BenchDrive::Reink, now_ms);
    const size_t after_bench = chip.inverted_displays.size();

    for (int partial = 31; partial <= 60; partial++, now_ms += 1000)
        driver.present(counted_frame(partial), ports::Refresh::Partial, now_ms);

    const std::vector<bool> product(
        chip.inverted_displays.begin() + static_cast<std::ptrdiff_t>(after_bench),
        chip.inverted_displays.end());
    REQUIRE(product.size() == 30);
    CHECK(std::count(product.begin(), product.end(), true) == 1);
    CHECK(product.back());
}

TEST_CASE(
    "ssd1681: on a panel that fades unpowered, the first partial after the rails come up re-inks, "
    "and the partials that find them up do not") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = fading_driver(chip);
    driver.set_drive(ports::PanelDrive::Held);
    driver.present(counted_frame(0), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
    REQUIRE_FALSE(chip.rails_on);

    uint32_t now_ms = 2000;
    for (int partial = 1; partial <= 3; partial++, now_ms += 1000)
        driver.present(counted_frame(partial), ports::Refresh::Partial, now_ms);

    CHECK(chip.inverted_displays == std::vector<bool>{false, true, false, false});
    CHECK(chip.rails_on);
}

TEST_CASE(
    "ssd1681: on the standard drive, a panel that fades unpowered re-inks every partial, since "
    "each one brings the rails up") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = fading_driver(chip);
    driver.present(counted_frame(0), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));

    uint32_t now_ms = 2000;
    for (int partial = 1; partial <= 3; partial++, now_ms += 1000)
        driver.present(counted_frame(partial), ports::Refresh::Partial, now_ms);

    CHECK(chip.inverted_displays == std::vector<bool>{false, true, true, true});
}

TEST_CASE(
    "ssd1681: on a panel that fades unpowered, a black wipe brings the rails up, so the page "
    "behind it needs no re-ink") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = fading_driver(chip);
    driver.set_drive(ports::PanelDrive::Held);
    driver.present(counted_frame(0), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
    driver.paint_black(2000);
    REQUIRE(driver.ready(3000));

    driver.present(counted_frame(1), ports::Refresh::Partial, 4000);

    CHECK_FALSE(chip.inverted_displays.back());
}

TEST_CASE("ssd1681: a panel that holds its ink unpowered is never re-inked as its rails come up") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = painted_driver(chip);

    driver.present(counted_frame(1), ports::Refresh::Partial, 2000);
    REQUIRE(driver.ready(3000));
    driver.set_drive(ports::PanelDrive::Held);
    driver.present(counted_frame(2), ports::Refresh::Partial, 4000);

    CHECK(chip.inverted_displays == std::vector<bool>{false, false, false});
}

TEST_CASE(
    "ssd1681: a rest takes down the rails the held drive left up, once, and the next partial on a "
    "panel that fades unpowered re-inks") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = fading_driver(chip);
    driver.set_drive(ports::PanelDrive::Held);
    driver.present(counted_frame(0), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
    driver.present(counted_frame(1), ports::Refresh::Partial, 2000);

    CHECK_FALSE(driver.rest(2100));
    REQUIRE(driver.ready(3000));
    REQUIRE(chip.rails_on);
    CHECK(driver.rest(8000));
    CHECK_FALSE(chip.rails_on);
    REQUIRE(driver.ready(9000));
    CHECK_FALSE(driver.rest(9000));

    driver.present(counted_frame(2), ports::Refresh::Partial, 10000);
    CHECK(chip.inverted_displays.back());
    CHECK(chip.rails_on);
}
