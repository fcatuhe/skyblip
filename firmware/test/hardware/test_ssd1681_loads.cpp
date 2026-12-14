#include <algorithm>
#include <cstdint>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "hardware/platform/host/clock.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

namespace {

parts::Ssd1681Glass block_frame() {
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.rectangle(20, 40, 80, 80, true, true);
    return canvas;
}

struct Bench {
    models::Ssd1681 chip;
    platform::host::Clock clock;
    parts::Ssd1681 driver = driver_for(chip);

    Bench() {
        chip.attach_clock(clock);
        driver.begin();
        driver.present(block_frame(), ports::Refresh::Full, 0);
        clock.set_milliseconds(parts::Ssd1681::kReadyAfterFullMs + models::Ssd1681::kFullBusyMs);
        REQUIRE(driver.ready(clock.milliseconds()));
    }

    uint32_t timed_refresh_ms(std::optional<int8_t> celsius, parts::LutMode mode) {
        (void)driver.load_waveform(celsius, mode, clock);
        const uint32_t began_ms = clock.milliseconds();
        driver.run_loaded_table(mode, began_ms);
        while (!driver.ready(clock.milliseconds()))
            clock.set_milliseconds(clock.milliseconds() + 10);
        return clock.milliseconds() - began_ms;
    }
};

}

TEST_CASE(
    "ssd1681: a loaded table runs on the sequence that runs it without loading another, with the "
    "frame on the glass in both banks, so the glass ends as it was") {
    struct Case {
        parts::LutMode mode;
        uint8_t sequence;
    };
    for (const Case run : {Case{parts::LutMode::Mode2, 0xCF}, Case{parts::LutMode::Mode1, 0xC7}}) {
        CAPTURE(static_cast<int>(run.mode));
        Bench bench;
        const parts::Ssd1681Glass shown = bench.chip.framebuffer();
        (void)bench.driver.load_waveform(int8_t{-10}, run.mode, bench.clock);
        const int loads = bench.chip.lut_loads;
        const auto table = bench.chip.lut;

        bench.driver.run_loaded_table(run.mode, bench.clock.milliseconds());

        CHECK(bench.chip.sequences.back() == run.sequence);
        CHECK(bench.chip.lut_loads == loads);
        CHECK(bench.chip.lut == table);
        CHECK(bench.chip.ram == bench.chip.ram_previous);
        CHECK(std::equal(shown.data(), shown.data() + shown.bytes(),
                         bench.chip.framebuffer().data()));
    }
}

TEST_CASE(
    "ssd1681: a loaded table holds the glass busy as long as the table runs, longer at -10 C than "
    "at 50 C on a model whose table follows the temperature, and as long on one whose table does "
    "not") {
    Bench follows;
    follows.chip.cold_table_ms_per_celsius = 20;
    CHECK(follows.timed_refresh_ms(int8_t{-10}, parts::LutMode::Mode1) ==
          models::Ssd1681::kFullBusyMs + 60 * 20);
    CHECK(follows.timed_refresh_ms(int8_t{50}, parts::LutMode::Mode1) ==
          models::Ssd1681::kFullBusyMs);

    Bench constant;
    CHECK(constant.timed_refresh_ms(int8_t{-10}, parts::LutMode::Mode1) ==
          models::Ssd1681::kFullBusyMs);
    CHECK(constant.timed_refresh_ms(int8_t{50}, parts::LutMode::Mode1) ==
          models::Ssd1681::kFullBusyMs);
    CHECK(constant.timed_refresh_ms(int8_t{-10}, parts::LutMode::Mode2) ==
          constant.timed_refresh_ms(int8_t{50}, parts::LutMode::Mode2));
}

TEST_CASE(
    "ssd1681: once the loads are done, the temperature comes from the sensor again and the "
    "product's partial table is back in place of the last one written") {
    Bench bench;
    bench.chip.sensed_celsius = 27;
    (void)bench.timed_refresh_ms(int8_t{-10}, parts::LutMode::Mode1);
    (void)bench.driver.check_crc_covers_lut();

    bench.driver.restore_stock_table();

    uint8_t temperature[parts::register_bytes(parts::PanelRegister::Temperature)]{};
    REQUIRE(bench.driver.read_register(parts::PanelRegister::Temperature, temperature));
    CHECK(temperature[0] == 27);
    CHECK(bench.chip.sequences.back() == 0xB9);
    CHECK(std::all_of(bench.chip.lut.begin(), bench.chip.lut.end(),
                      [](uint8_t byte) { return byte == 0x20 + 27; }));
}
