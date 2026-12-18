#include <algorithm>
#include <cstdint>
#include <vector>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "hardware/platform/host/clock.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

namespace {

constexpr parts::PanelId kFadingLot{
    {0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00},
    {0xCA, 0xFE, 0x00, 0x16, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00},
    true};

constexpr parts::BottomLeftCorner kSquareCorner{27, 160};

parts::Ssd1681Glass block_frame(int counter) {
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.rectangle(20, 40, 80, 80, true, true);
    canvas.set_pixel(150 + counter, 180, true);
    return canvas;
}

std::vector<uint8_t> sequences_since(const models::Ssd1681& chip, size_t from) {
    return {chip.sequences.begin() + static_cast<std::ptrdiff_t>(from), chip.sequences.end()};
}

size_t last_command(const models::Ssd1681& chip, uint8_t opcode) {
    const auto found = std::find(chip.commands.rbegin(), chip.commands.rend(), opcode);
    return found == chip.commands.rend() ? chip.commands.size()
                                         : static_cast<size_t>(chip.commands.rend() - found - 1);
}

}

TEST_CASE(
    "ssd1681: a register reads back on the data line, released before D/C rises, with chip select "
    "held across it") {
    models::Ssd1681 chip;
    chip.panel_id = kFadingLot;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();

    uint8_t option[parts::register_bytes(parts::PanelRegister::DisplayOption)]{};
    uint8_t user_id[parts::register_bytes(parts::PanelRegister::UserId)]{};
    REQUIRE(driver.read_register(parts::PanelRegister::DisplayOption, option));
    REQUIRE(driver.read_register(parts::PanelRegister::UserId, user_id));

    CHECK(option[2] == 0x04);
    CHECK(option[6] == 0x40);
    CHECK(user_id[0] == 0xCA);
    CHECK(user_id[4] == 0x81);
    CHECK(chip.register_reads == 2);
    CHECK(chip.data_line_contentions == 0);
    CHECK(chip.commands.back() == 0x2E);
}

TEST_CASE("ssd1681: a waveform loads at a written temperature and reports the VCOM it brought") {
    models::Ssd1681 chip;
    chip.otp_vcom_mode1 = 0x50;
    chip.otp_vcom_mode2 = 0x3C;
    parts::Ssd1681 driver = driver_for(chip);
    platform::host::Clock clock;
    driver.begin();
    const size_t before = chip.sequences.size();

    const parts::WaveformLoad mode2 =
        driver.load_waveform(int8_t{-10}, parts::LutMode::Mode2, clock);
    const parts::WaveformLoad mode1 =
        driver.load_waveform(int8_t{45}, parts::LutMode::Mode1, clock);

    CHECK(sequences_since(chip, before) == std::vector<uint8_t>{0x99, 0x91});
    CHECK(mode2.answered);
    CHECK(mode2.settled);
    CHECK_FALSE(mode2.sensed);
    CHECK(mode2.temperature_dc == -100);
    CHECK(mode2.vcom == 0x3C);
    CHECK(mode1.temperature_dc == 450);
    CHECK(mode1.vcom == 0x50);
    CHECK(mode1.crc != mode2.crc);
}

TEST_CASE("ssd1681: a waveform loaded at the sensor's reading reports what the sensor read") {
    models::Ssd1681 chip;
    chip.sensed_celsius = 31;
    parts::Ssd1681 driver = driver_for(chip);
    platform::host::Clock clock;
    driver.begin();
    const size_t written_before = std::count(chip.commands.begin(), chip.commands.end(), 0x1A);

    const parts::WaveformLoad load =
        driver.load_waveform(std::nullopt, parts::LutMode::Mode2, clock);

    CHECK(load.sensed);
    CHECK(load.temperature_dc == 310);
    CHECK(chip.sequences.back() == 0xB9);
    CHECK(std::count(chip.commands.begin(), chip.commands.end(), 0x1A) == written_before);
}

TEST_CASE("ssd1681: the CRC check compares the loaded table's CRC with LilyGO's written one") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    platform::host::Clock clock;
    driver.begin();
    (void)driver.load_waveform(int8_t{20}, parts::LutMode::Mode2, clock);

    const parts::CrcCheck check = driver.check_crc_covers_lut();

    CHECK(check.answered);
    CHECK(check.before != check.after);
    CHECK(chip.lut[1] == 0x40);
    CHECK(chip.lut[152] == 0x00);
}

TEST_CASE("ssd1681: each bench drive ends its partial with its own update sequence") {
    struct Case {
        parts::BenchDrive drive;
        std::vector<uint8_t> sequences;
    };
    const Case cases[] = {
        {parts::BenchDrive::Stock, {0xFF, 0xFF}},
        {parts::BenchDrive::Held, {0xFC, 0xFC, 0x03}},
        {parts::BenchDrive::Split, {0xC0, 0x3C, 0x3C, 0x03}},
        {parts::BenchDrive::Vcom, {0xB9, 0xCF, 0xB9, 0xCF}},
        {parts::BenchDrive::Lilygo, {0xCF, 0xCF}},
        {parts::BenchDrive::Reink, {0xFF, 0xFF}},
        {parts::BenchDrive::Reink5, {0xFF, 0xFF}},
        {parts::BenchDrive::LilygoFast, {0xCF, 0xCF}},
        {parts::BenchDrive::Rested, {0xFC, 0xFC, 0x03}},
    };
    for (const Case& run : cases) {
        CAPTURE(static_cast<int>(run.drive));
        models::Ssd1681 chip;
        parts::Ssd1681 driver = driver_for(chip);
        driver.begin();
        driver.present(block_frame(0), ports::Refresh::Full, 0);
        REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
        const size_t before = chip.sequences.size();

        driver.prepare_drive(run.drive, kSquareCorner, 2000);
        for (int partial = 1; partial <= 2; partial++)
            driver.present_drive(block_frame(partial), run.drive, false, 2000 + partial * 1000);
        driver.finish_drive(run.drive, 5000);

        CHECK(sequences_since(chip, before) == run.sequences);
    }
}

TEST_CASE("ssd1681: the VCOM drive sets -1.0 V after the load that would restore the OTP's") {
    models::Ssd1681 chip;
    chip.otp_vcom_mode2 = 0x3C;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(block_frame(0), ports::Refresh::Full, 0);

    driver.present_drive(block_frame(1), parts::BenchDrive::Vcom, false, 2000);

    CHECK(chip.vcom == 0x28);
    CHECK(last_command(chip, 0x2C) > last_command(chip, 0x24));
}

TEST_CASE("ssd1681: the LilyGO drive writes its table and voltages and leaves 0x37 alone") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(block_frame(0), ports::Refresh::Full, 0);

    driver.prepare_drive(parts::BenchDrive::Lilygo, kSquareCorner, 2000);
    driver.present_drive(block_frame(1), parts::BenchDrive::Lilygo, false, 3000);

    for (const uint8_t opcode : {0x32, 0x3F, 0x03, 0x04, 0x2C}) {
        CAPTURE(opcode);
        CHECK(chip.saw_command(opcode));
    }
    CHECK(chip.vcom == 0x28);
    CHECK(chip.lut[0] == 0x00);
    CHECK(chip.lut[1] == 0x40);
    CHECK(chip.lut[60] == 0x0F);
    CHECK_FALSE(chip.saw_command(0x37));
    CHECK(chip.otp_commands == 0);
}

TEST_CASE("ssd1681: the fast LilyGO drive halves TP0A in the table and keeps the voltages") {
    models::Ssd1681 lilygo_chip;
    parts::Ssd1681 lilygo = driver_for(lilygo_chip);
    lilygo.begin();
    lilygo.present(block_frame(0), ports::Refresh::Full, 0);
    lilygo.prepare_drive(parts::BenchDrive::Lilygo, kSquareCorner, 2000);

    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(block_frame(0), ports::Refresh::Full, 0);

    driver.prepare_drive(parts::BenchDrive::LilygoFast, kSquareCorner, 2000);
    driver.present_drive(block_frame(1), parts::BenchDrive::LilygoFast, false, 3000);

    for (const uint8_t opcode : {0x32, 0x3F, 0x03, 0x04, 0x2C}) {
        CAPTURE(opcode);
        CHECK(chip.saw_command(opcode));
    }
    CHECK(chip.vcom == 0x28);
    CHECK(chip.lut[60] == 0x07);
    for (size_t i = 0; i < chip.lut.size(); i++) {
        if (i == 60) continue;
        CAPTURE(i);
        CHECK(chip.lut[i] == lilygo_chip.lut[i]);
    }
    CHECK(chip.sequences.back() == 0xCF);
    CHECK_FALSE(chip.rails_on);
    CHECK_FALSE(chip.saw_command(0x37));
    CHECK(chip.otp_commands == 0);
}

TEST_CASE("ssd1681: the rested drive holds its rails between partials and rest_drive drops them") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(block_frame(0), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
    const size_t before = chip.sequences.size();

    driver.prepare_drive(parts::BenchDrive::Rested, kSquareCorner, 2000);
    driver.present_drive(block_frame(1), parts::BenchDrive::Rested, true, 3000);
    CHECK(chip.rails_on);
    CHECK(chip.inverted_displays.back());
    driver.rest_drive(4000);
    CHECK_FALSE(chip.rails_on);
    driver.present_drive(block_frame(2), parts::BenchDrive::Rested, false, 9000);
    CHECK(chip.rails_on);
    CHECK_FALSE(chip.inverted_displays.back());
    driver.finish_drive(parts::BenchDrive::Rested, 10000);
    CHECK_FALSE(chip.rails_on);
    CHECK(chip.scanned_gates == 200);
    CHECK(sequences_since(chip, before) == std::vector<uint8_t>{0xFC, 0x03, 0xFC, 0x03});
}

TEST_CASE("ssd1681: a bench reset resets the chip and the next present is a full refresh") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(block_frame(0), ports::Refresh::Full, 0);
    driver.prepare_drive(parts::BenchDrive::Lilygo, kSquareCorner, 2000);
    const int resets = chip.reset_pulses;
    const size_t commands = chip.commands.size();

    driver.reset_bench();
    driver.present(block_frame(1), ports::Refresh::Partial, 3000);

    CHECK(chip.reset_pulses == resets + 1);
    CHECK(last_command(chip, 0x12) >= commands);
    CHECK(chip.sequences.back() == 0xF7);
    CHECK(chip.vcom == chip.otp_vcom_mode1);
}
