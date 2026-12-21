#include <cstring>

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "products/skyblip_go/pages/screen_test.h"
#include "test/support/glass_text.h"

using namespace skyblip;

namespace {

constexpr int kPartials = 20;
constexpr int kReferenceRight = go::kScreenTestReferenceX + go::kScreenTestReferenceSide - 1;
constexpr parts::BottomLeftCorner kCorner{kReferenceRight, go::kScreenTestReferenceY};

go::Glass frame(int counter) {
    go::Glass glass;
    go::draw_screen_test(glass, go::ScreenTestFrame{1, 5, "STOCK", counter, counter == kPartials});
    return glass;
}

int gate_of(parts::GlassRotation rotation, int x, int y) {
    return rotation == parts::GlassRotation::Degrees270 ? go::kGlassWidth - 1 - x : y;
}

struct Drive {
    models::Ssd1681 chip;
    parts::Ssd1681 driver;

    explicit Drive(parts::GlassRotation rotation)
        : driver(chip, chip, chip, chip, chip.dc_pin, chip.reset_pin, chip.busy_pin, nullptr,
                 rotation) {
        driver.begin();
        driver.present(frame(0), ports::Refresh::Full, 0);
        driver.prepare_drive(parts::BenchDrive::Stock, kCorner, 2000);
        for (int counter = 1; counter <= kPartials; counter++)
            driver.present_drive(frame(counter), parts::BenchDrive::Stock, false,
                                 2000 + counter * 1000);
    }

    bool shows_last_frame() const {
        for (size_t i = 0; i < parts::Ssd1681Glass::kBytes; i++)
            if (chip.framebuffer().data()[i] != static_cast<uint8_t>(~chip.ram[i])) return false;
        return true;
    }
};

constexpr parts::GlassRotation kRotations[] = {parts::GlassRotation::Degrees0,
                                               parts::GlassRotation::Degrees270};

}

TEST_CASE(
    "screen test page: on either glass, the counter, PRESS and the block sit on gates a drive "
    "scans, and the reference square on gates it leaves to the full refresh") {
    for (const parts::GlassRotation rotation : kRotations) {
        CAPTURE(static_cast<int>(rotation));
        const Drive drive(rotation);

        CHECK(drive.shows_last_frame());
        const int square =
            gate_of(rotation, go::kScreenTestReferenceX + 2, go::kScreenTestReferenceY + 2);
        const int block = gate_of(rotation, go::kScreenTestBlockX + 2, go::kScreenTestBlockY + 2);
        const int block_far =
            gate_of(rotation, go::kScreenTestBlockX + go::kScreenTestBlockSide - 1,
                    go::kScreenTestBlockY + go::kScreenTestBlockSide - 1);
        CHECK(drive.chip.gate_drives[static_cast<size_t>(square)] == 1);
        CHECK(drive.chip.gate_drives[static_cast<size_t>(block)] == 1 + kPartials);
        CHECK(drive.chip.gate_drives[static_cast<size_t>(block_far)] == 1 + kPartials);
    }
}

TEST_CASE(
    "screen test page: the reference square is black beside the bottom lines, left of the "
    "drive's name and of KEEP IT STILL") {
    const go::Glass glass = frame(kPartials);

    CHECK(glass.get_pixel(go::kScreenTestReferenceX, go::kScreenTestReferenceY));
    CHECK(glass.get_pixel(kReferenceRight,
                          go::kScreenTestReferenceY + go::kScreenTestReferenceSide - 1));
    CHECK_FALSE(glass.get_pixel(kReferenceRight + 1, go::kScreenTestReferenceY));
    CHECK(reads_in(glass, "1/5 STOCK", kReferenceRight + 1, go::kScreenTestReferenceY - 10,
                   go::kGlassWidth, go::kGlassHeight, go::kFrameScale));
    CHECK(reads_in(glass, go::kScreenTestKeepStill, kReferenceRight + 1, go::kScreenTestReferenceY,
                   go::kGlassWidth, go::kGlassHeight, go::kFrameScale));
}
