#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "test/support/ssd1681_rig.h"

using namespace skyblip;

namespace {

constexpr int kSquareX = 4;
constexpr int kSquareY = 160;
constexpr int kSquareSide = 24;
constexpr parts::BottomLeftCorner kCorner{kSquareX + kSquareSide - 1, kSquareY};

parts::Ssd1681Glass square_frame(int counter, bool square) {
    parts::Ssd1681Glass canvas;
    canvas.clear(true);
    canvas.rectangle(40, 40, 80, 80, true, true);
    canvas.set_pixel(150 + counter, 60, true);
    canvas.rectangle(kSquareX, kSquareY, kSquareSide, kSquareSide, square, true);
    return canvas;
}

parts::Ssd1681 turned_driver_for(models::Ssd1681& chip) {
    return parts::Ssd1681(chip, chip, chip, chip, chip.dc_pin, chip.reset_pin, chip.busy_pin, -1,
                          parts::GlassRotation::Degrees270);
}

constexpr int turned_gate(int canvas_x) { return 199 - canvas_x; }

constexpr parts::BenchDrive kDrives[] = {parts::BenchDrive::Stock,  parts::BenchDrive::Held,
                                         parts::BenchDrive::Split,  parts::BenchDrive::Vcom,
                                         parts::BenchDrive::Lilygo, parts::BenchDrive::Reink,
                                         parts::BenchDrive::Reink5};

}

TEST_CASE(
    "ssd1681: every bench drive scans only the gates above the bottom-left corner, so the square "
    "there keeps the full refresh's black, then scans all 200 gates again") {
    for (const parts::BenchDrive drive : kDrives) {
        CAPTURE(static_cast<int>(drive));
        models::Ssd1681 chip;
        parts::Ssd1681 driver = driver_for(chip);
        driver.begin();
        driver.present(square_frame(0, true), ports::Refresh::Full, 0);
        REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));
        const auto painted = chip.gate_drives;

        driver.prepare_drive(drive, kCorner, 2000);
        CHECK(chip.scanned_gates == kSquareY);
        for (int partial = 1; partial <= 2; partial++)
            driver.present_drive(square_frame(partial, false), drive, false, 2000 + partial * 1000);

        CHECK(chip.framebuffer().get_pixel(kSquareX + 1, kSquareY + 1));
        CHECK(chip.framebuffer().get_pixel(152, 60));
        CHECK(chip.gate_drives[kSquareY] == painted[kSquareY]);
        CHECK(chip.gate_drives[199] == painted[199]);
        CHECK(chip.gate_drives[kSquareY - 1] == painted[kSquareY - 1] + 2);
        CHECK(chip.gate_drives[60] == painted[60] + 2);

        driver.finish_drive(drive, 5000);
        CHECK(chip.scanned_gates == 200);
    }
}

TEST_CASE(
    "ssd1681: on a glass turned 270 degrees, the gates a bench drive leaves unscanned lie left "
    "of the corner") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = turned_driver_for(chip);
    driver.begin();
    driver.present(square_frame(0, true), ports::Refresh::Full, 0);
    REQUIRE(driver.ready(parts::Ssd1681::kReadyAfterFullMs));

    driver.prepare_drive(parts::BenchDrive::Stock, kCorner, 2000);
    driver.present_drive(square_frame(1, false), parts::BenchDrive::Stock, false, 3000);

    CHECK(chip.scanned_gates == turned_gate(kSquareX + kSquareSide - 1));
    CHECK(chip.framebuffer().get_pixel(kSquareY + 1, turned_gate(kSquareX)));
    CHECK(chip.gate_drives[turned_gate(kSquareX)] == 1);
    CHECK(chip.gate_drives[turned_gate(kSquareX + kSquareSide)] == 2);
    CHECK(chip.gate_drives[turned_gate(60)] == 2);
    CHECK(chip.framebuffer().get_pixel(60, turned_gate(151)));
}

TEST_CASE("ssd1681: a bench reset scans all 200 gates again, whatever a drive left") {
    models::Ssd1681 chip;
    parts::Ssd1681 driver = driver_for(chip);
    driver.begin();
    driver.present(square_frame(0, true), ports::Refresh::Full, 0);
    driver.prepare_drive(parts::BenchDrive::Lilygo, kCorner, 2000);
    REQUIRE(chip.scanned_gates == kSquareY);

    driver.reset_bench();
    driver.present(square_frame(1, false), ports::Refresh::Partial, 3000);

    CHECK(chip.scanned_gates == 200);
    CHECK_FALSE(chip.framebuffer().get_pixel(kSquareX + 1, kSquareY + 1));
}
