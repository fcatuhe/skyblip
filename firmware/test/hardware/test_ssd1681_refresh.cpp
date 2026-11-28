#include <cstring>
#include <vector>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

TEST_CASE("ssd1681: the first present after begin() is a full refresh, whatever was asked" *
          doctest::test_suite("main")) {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Partial, 0);
    CHECK(chip.last_full);

    refresh_to_ready(driver, 0);
    driver.present(canvas, ports::Refresh::Partial, 5000);
    CHECK_FALSE(chip.last_full);
}

TEST_CASE("ssd1681: paint_black drives every pixel from white, on the partial waveform") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    driver.paint_black(0);
    CHECK_FALSE(chip.last_full);
    REQUIRE(chip.ram_previous.size() == parts::Ssd1681Glass::kBytes);
    REQUIRE(chip.ram.size() == parts::Ssd1681Glass::kBytes);
    for (uint8_t byte : chip.ram_previous) REQUIRE(byte == 0xFF);
    for (uint8_t byte : chip.ram) REQUIRE(byte == 0x00);
    CHECK(chip.framebuffer().count_black() ==
          parts::Ssd1681::kGlassWidth * parts::Ssd1681::kGlassHeight);
}

TEST_CASE("ssd1681: paint_black leaves the rails up, and the frame behind it takes them down") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    driver.paint_black(0);
    CHECK(chip.rails_on);
    CHECK(driver.ready(parts::Ssd1681::kReadyAfterPartialMs));

    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    driver.present(canvas, ports::Refresh::Partial, 1000);
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: power_off() takes down the rails a wipe left up") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    driver.paint_black(0);
    REQUIRE(chip.rails_on);
    driver.power_off();
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: a paint_black leaves the glass known, and the page after it is a partial") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    driver.paint_black(0);
    CHECK(driver.ready(parts::Ssd1681::kReadyAfterPartialMs));
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    driver.present(canvas, ports::Refresh::Partial, 1000);
    CHECK_FALSE(chip.last_full);
    for (uint8_t byte : chip.ram_previous) REQUIRE(byte == 0x00);
}

TEST_CASE("ssd1681: the panel says which refresh is in flight, and for how long") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    CHECK_FALSE(driver.refreshing());

    driver.present(canvas, ports::Refresh::Full, 0);
    CHECK(driver.refreshing());
    CHECK(driver.refresh_mode() == ports::Refresh::Full);
    refresh_to_ready(driver, 0);
    CHECK_FALSE(driver.refreshing());

    driver.present(canvas, ports::Refresh::Partial, 5000);
    CHECK(driver.refreshing());
    CHECK(driver.refresh_mode() == ports::Refresh::Partial);
    CHECK_FALSE(driver.ready(5000 + parts::Ssd1681::kReadyAfterPartialMs - 1));
    CHECK(driver.refreshing());
    CHECK(driver.ready(5000 + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK_FALSE(driver.refreshing());
}

TEST_CASE("ssd1681: present() rewrites the previous-image bank so the panel diffs the truth") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass first;
    first.clear(true);
    first.set_pixel(10, 10, true);
    driver.present(first, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);

    parts::Ssd1681Glass second;
    second.clear(true);
    second.set_pixel(20, 20, true);
    driver.present(second, ports::Refresh::Partial, 5000);

    REQUIRE(chip.ram_previous.size() == parts::Ssd1681Glass::kBytes);
    REQUIRE(chip.ram.size() == parts::Ssd1681Glass::kBytes);
    parts::Ssd1681Glass glass;
    for (size_t i = 0; i < parts::Ssd1681Glass::kBytes; i++)
        glass.data()[i] = static_cast<uint8_t>(~chip.ram_previous[i]);
    CHECK(glass.get_pixel(10, 10));
    CHECK_FALSE(glass.get_pixel(20, 20));
}

TEST_CASE("ssd1681: a full refresh puts the new frame in both banks, not the old one in 0x26") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    parts::Ssd1681Glass first;
    first.clear(true);
    first.set_pixel(10, 10, true);
    driver.present(first, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);

    parts::Ssd1681Glass second;
    second.clear(true);
    second.set_pixel(20, 20, true);
    driver.present(second, ports::Refresh::Full, 5000);
    REQUIRE(chip.ram.size() == parts::Ssd1681Glass::kBytes);
    CHECK(chip.ram_previous == chip.ram);
}

TEST_CASE("ssd1681: the border follows the waveform on a wash and is held at VCOM on a partial") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    CHECK(chip.border == 0x05);
    refresh_to_ready(driver, 0);

    canvas.set_pixel(5, 5, true);
    driver.present(canvas, ports::Refresh::Partial, 5000);
    CHECK(chip.border == 0x80);
}

TEST_CASE("ssd1681: every refresh ends with the rails down, the partial as well as the wash") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    CHECK_FALSE(chip.rails_on);

    canvas.set_pixel(5, 5, true);
    driver.present(canvas, ports::Refresh::Partial, 5000);
    CHECK(driver.ready(5000 + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK_FALSE(chip.rails_on);

    canvas.set_pixel(6, 6, true);
    driver.present(canvas, ports::Refresh::Partial, 10000);
    CHECK(driver.ready(10000 + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: a run of partials costs one reset, not one per refresh") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    const int resets_before = chip.reset_pulses;

    for (int i = 0; i < 5; i++) {
        canvas.set_pixel(10 + i, 10, true);
        const uint32_t now_ms = 5000 + uint32_t(i) * 1000;
        driver.present(canvas, ports::Refresh::Partial, now_ms);
        CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));
    }
    CHECK(chip.reset_pulses == resets_before);
    CHECK(chip.powered);
    CHECK(chip.present_count == 6);
}

TEST_CASE("ssd1681: present() is non-blocking and ready() settles the panel without sleeping it") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    CHECK(driver.ready(0));
    driver.present(canvas, ports::Refresh::Full, 1000);

    CHECK_FALSE(driver.ready(1000));
    CHECK_FALSE(driver.ready(1000 + parts::Ssd1681::kReadyAfterFullMs - 1));

    const int sleeps_before = chip.deep_sleeps;
    CHECK(driver.ready(1000 + parts::Ssd1681::kReadyAfterFullMs));
    CHECK(chip.deep_sleeps == sleeps_before);
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: a present after deep sleep wakes the panel with a reset pulse") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    driver.power_off();
    CHECK_FALSE(chip.powered);

    const int resets_before = chip.reset_pulses;
    canvas.set_pixel(50, 50, true);
    driver.present(canvas, ports::Refresh::Partial, 5000);
    CHECK(chip.reset_pulses == resets_before + 1);
    CHECK(chip.powered);
    CHECK(chip.present_count == 2);
}

TEST_CASE("ssd1681: a hung BUSY line times out, re-initialises, and forces the next full") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);

    driver.present(canvas, ports::Refresh::Partial, 5000);
    chip.busy_stuck = true;
    CHECK_FALSE(driver.ready(5000 + parts::Ssd1681::kReadyAfterPartialMs));
    CHECK_FALSE(driver.ready(5000 + parts::Ssd1681::kBusyTimeoutMs - 1));

    const int resets_before = chip.reset_pulses;
    CHECK(driver.ready(5000 + parts::Ssd1681::kBusyTimeoutMs));
    CHECK(chip.reset_pulses > resets_before);

    chip.busy_stuck = false;
    driver.present(canvas, ports::Refresh::Partial, 20000);
    CHECK(chip.last_full);
}

TEST_CASE("ssd1681: the panel a hung BUSY left mid-refresh is re-initialised with its rails down") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Partial, 0);
    chip.busy_stuck = true;
    const int sleeps_before = chip.deep_sleeps;
    REQUIRE(driver.ready(parts::Ssd1681::kBusyTimeoutMs));
    CHECK_FALSE(chip.rails_on);
    CHECK(chip.deep_sleeps == sleeps_before);
    CHECK(chip.powered);
}

TEST_CASE(
    "ssd1681: a panel that never released BUSY loses its shadow, so the next refresh is full") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    chip.busy_stuck = true;
    const int resets_before = chip.reset_pulses;
    driver.power_off();

    chip.busy_stuck = false;
    driver.present(canvas, ports::Refresh::Partial, 60000);
    CHECK(chip.reset_pulses > resets_before);
    CHECK(chip.last_full);
}

TEST_CASE("ssd1681: power_off() sleeps the panel whatever waveform ran last") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    canvas.set_pixel(9, 9, true);
    driver.present(canvas, ports::Refresh::Partial, 1000);
    driver.power_off();
    CHECK_FALSE(chip.powered);
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: power_off() after the full park frame leaves nothing powered") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    canvas.clear(true);
    driver.present(canvas, ports::Refresh::Full, 1000);
    driver.power_off();
    CHECK_FALSE(chip.powered);
    CHECK_FALSE(chip.rails_on);
}

TEST_CASE("ssd1681: power_off() parks a sleeping panel without touching it twice") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    parts::Ssd1681Glass canvas;
    canvas.clear(true);

    driver.present(canvas, ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    driver.power_off();
    const int sleeps_before = chip.deep_sleeps;
    driver.power_off();
    CHECK(chip.deep_sleeps == sleeps_before);
    CHECK_FALSE(chip.powered);
}

namespace {
constexpr int kPeriod = parts::Ssd1681::kReinkPeriodPartials;

parts::Ssd1681Glass radar_frame(int frame) {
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

uint32_t present_without_reink(parts::Ssd1681& driver, const models::Ssd1681& chip, int first_frame,
                               int count, uint32_t now_ms) {
    for (int frame = first_frame; frame < first_frame + count; frame++) {
        driver.present(radar_frame(frame), ports::Refresh::Partial, now_ms);
        CHECK_FALSE(previous_is_the_inverse_of_new(chip));
        now_ms += 1000;
        CHECK(driver.ready(now_ms));
    }
    return now_ms;
}

uint32_t start_on_a_full(parts::Ssd1681& driver) {
    driver.begin();
    driver.present(radar_frame(0), ports::Refresh::Full, 0);
    refresh_to_ready(driver, 0);
    return 5000;
}
}

TEST_CASE("ssd1681: one partial in kReinkPeriodPartials drives every pixel to its colour again") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver);

    now_ms = present_without_reink(driver, chip, 1, kPeriod - 1, now_ms);
    driver.present(radar_frame(kPeriod), ports::Refresh::Partial, now_ms);
    CHECK_FALSE(chip.last_full);
    CHECK(previous_is_the_inverse_of_new(chip));
    CHECK(std::memcmp(chip.framebuffer().data(), radar_frame(kPeriod).data(),
                      parts::Ssd1681Glass::kBytes) == 0);
    CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));

    now_ms = present_without_reink(driver, chip, kPeriod + 1, kPeriod - 1, now_ms + 1000);
    driver.present(radar_frame(2 * kPeriod), ports::Refresh::Partial, now_ms);
    CHECK(previous_is_the_inverse_of_new(chip));
}

TEST_CASE("ssd1681: the partial after a re-ink diffs against the frame the re-ink showed") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver);

    now_ms = present_without_reink(driver, chip, 1, kPeriod - 1, now_ms);
    driver.present(radar_frame(kPeriod), ports::Refresh::Partial, now_ms);
    const std::vector<uint8_t> reinked = chip.ram;
    CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));

    present_without_reink(driver, chip, kPeriod + 1, 1, now_ms + 1000);
    CHECK(chip.ram_previous == reinked);
}

TEST_CASE("ssd1681: a full refresh restarts the count to the next re-ink") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver);

    now_ms = present_without_reink(driver, chip, 1, kPeriod - 1, now_ms);
    driver.present(radar_frame(kPeriod), ports::Refresh::Full, now_ms);
    refresh_to_ready(driver, now_ms);

    present_without_reink(driver, chip, kPeriod + 1, kPeriod - 1, now_ms + 5000);
}

TEST_CASE("ssd1681: a wipe restarts the count to the next re-ink") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver);

    now_ms = present_without_reink(driver, chip, 1, kPeriod - 1, now_ms);
    driver.paint_black(now_ms);
    CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));

    present_without_reink(driver, chip, kPeriod, kPeriod - 1, now_ms + 1000);
}

TEST_CASE(
    "ssd1681: a redrive drives every pixel at once and restarts the count to the next re-ink") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    uint32_t now_ms = start_on_a_full(driver);

    now_ms = present_without_reink(driver, chip, 1, 3, now_ms);
    driver.present(radar_frame(3), ports::Refresh::Redrive, now_ms);
    CHECK_FALSE(chip.last_full);
    CHECK(previous_is_the_inverse_of_new(chip));
    CHECK(std::memcmp(chip.framebuffer().data(), radar_frame(3).data(),
                      parts::Ssd1681Glass::kBytes) == 0);
    CHECK(driver.ready(now_ms + parts::Ssd1681::kReadyAfterPartialMs));

    present_without_reink(driver, chip, 4, kPeriod - 1, now_ms + 1000);
}
