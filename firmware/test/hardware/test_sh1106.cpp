#include <array>
#include <initializer_list>

#include "doctest/doctest.h"
#include "hardware/parts/sh1106/model.h"
#include "hardware/parts/sh1106/sh1106.h"

using namespace skyblip;

namespace {

using Framebuffer = std::array<uint8_t, parts::Sh1106::kFramebufferBytes>;

void set_pixel(Framebuffer& framebuffer, int x, int y) {
    framebuffer[static_cast<size_t>(y / 8 * parts::Sh1106::kColumns + x)] |=
        static_cast<uint8_t>(1 << (y % 8));
}

Framebuffer scattered() {
    Framebuffer framebuffer{};
    for (int y = 0; y < parts::Sh1106::kRows; y++)
        for (int x = 0; x < parts::Sh1106::kColumns; x++)
            if ((x * 7 + y * 13 + x * y) % 5 == 0) set_pixel(framebuffer, x, y);
    return framebuffer;
}

int pixels_off_from(const models::Sh1106& chip, const Framebuffer& framebuffer) {
    int off = 0;
    for (int y = 0; y < parts::Sh1106::kRows; y++)
        for (int x = 0; x < parts::Sh1106::kColumns; x++) {
            const uint8_t column =
                framebuffer[static_cast<size_t>(y / 8 * parts::Sh1106::kColumns + x)];
            off += chip.lit(x, y) != (((column >> (y % 8)) & 1) != 0) ? 1 : 0;
        }
    return off;
}

struct Bench {
    models::Sh1106 chip;
    parts::Sh1106 display{chip};
};

class BusWithMagnetometer : public io::I2c {
   public:
    static constexpr uint8_t kMagnetometer = 0x3C;
    static constexpr uint8_t kMagnetometerChipId = 0x80;

    explicit BusWithMagnetometer(models::Sh1106& chip) : chip_(chip) {}

    bool write(uint8_t address, const uint8_t* data, size_t bytes) override {
        if (address != kMagnetometer) return chip_.write(address, data, bytes);
        if (bytes > 1) magnetometer_registers_written++;
        return true;
    }
    bool read(uint8_t address, uint8_t* out, size_t bytes) override {
        if (address != kMagnetometer) return chip_.read(address, out, bytes);
        for (size_t i = 0; i < bytes; i++) out[i] = kMagnetometerChipId;
        return true;
    }

    int magnetometer_registers_written{0};

   private:
    models::Sh1106& chip_;
};

}

TEST_CASE("sh1106: bring-up sets the panel up for 128 by 64 and turns it on" *
          doctest::test_suite("main")) {
    Bench bench;

    REQUIRE(bench.display.begin() == Status::Ok);

    CHECK(int(bench.display.address()) == 0x3C);
    CHECK(bench.chip.display_on);
    CHECK(bench.chip.dc_dc_on);
    CHECK(int(bench.chip.multiplex) == 63);
    CHECK(int(bench.chip.display_offset) == 0);
    CHECK(int(bench.chip.start_line) == 0);
    CHECK(int(bench.chip.clock) == 0x50);
    CHECK(int(bench.chip.contrast) == parts::Sh1106::kContrastNormal);
    CHECK(bench.chip.segment_reversed);
    CHECK(bench.chip.com_reversed);
    CHECK_FALSE(bench.chip.inverted);
    CHECK_FALSE(bench.chip.all_points_on);
    CHECK(bench.chip.unknown_commands == 0);
}

TEST_CASE("sh1106: the memory's power-on noise is never lit") {
    Bench bench;

    REQUIRE(bench.display.begin() == Status::Ok);

    CHECK(bench.chip.most_pixels_lit_at_switch_on == 0);
    CHECK(bench.chip.lit_pixels() == 0);
}

TEST_CASE("sh1106: every pixel of the framebuffer lands on its own pixel of the glass" *
          doctest::test_suite("main")) {
    Bench bench;
    REQUIRE(bench.display.begin() == Status::Ok);
    const Framebuffer framebuffer = scattered();

    REQUIRE(bench.display.present(framebuffer.data()));

    CHECK(pixels_off_from(bench.chip, framebuffer) == 0);
    CHECK(bench.chip.lit_pixels() > 0);
}

TEST_CASE("sh1106: the glass starts two columns into the memory") {
    Bench bench;
    REQUIRE(bench.display.begin() == Status::Ok);
    Framebuffer framebuffer{};
    set_pixel(framebuffer, 0, 0);
    set_pixel(framebuffer, 127, 63);
    const uint8_t left_of_glass = bench.chip.ram[0][1];
    const uint8_t right_of_glass = bench.chip.ram[7][130];

    REQUIRE(bench.display.present(framebuffer.data()));

    CHECK(int(bench.chip.ram[0][2]) == 0x01);
    CHECK(int(bench.chip.ram[7][129]) == 0x80);
    CHECK(bench.chip.ram[0][1] == left_of_glass);
    CHECK(bench.chip.ram[7][130] == right_of_glass);
    CHECK(bench.chip.lit_pixels() == 2);
}

TEST_CASE("sh1106: a frame goes out in chunks a small I2C buffer holds") {
    Bench bench;
    REQUIRE(bench.display.begin() == Status::Ok);
    REQUIRE(bench.display.present(scattered().data()));

    CHECK(bench.chip.largest_data_bytes == 32);
}

TEST_CASE("sh1106: a new frame replaces the one before it") {
    Bench bench;
    REQUIRE(bench.display.begin() == Status::Ok);
    REQUIRE(bench.display.present(scattered().data()));
    Framebuffer framebuffer{};
    set_pixel(framebuffer, 64, 32);

    REQUIRE(bench.display.present(framebuffer.data()));

    CHECK(bench.chip.lit_pixels() == 1);
    CHECK(bench.chip.lit(64, 32));
}

TEST_CASE("sh1106: the panel dims, sleeps and wakes on the frame it held" *
          doctest::test_suite("main")) {
    Bench bench;
    const Framebuffer framebuffer = scattered();
    REQUIRE(bench.display.begin() == Status::Ok);
    REQUIRE(bench.display.present(framebuffer.data()));

    REQUIRE(bench.display.set_contrast(parts::Sh1106::kContrastDimmed));
    CHECK(int(bench.chip.contrast) == parts::Sh1106::kContrastDimmed);
    CHECK(pixels_off_from(bench.chip, framebuffer) == 0);

    REQUIRE(bench.display.sleep());
    CHECK_FALSE(bench.display.awake());
    CHECK(bench.chip.lit_pixels() == 0);

    REQUIRE(bench.display.wake());
    REQUIRE(bench.display.set_contrast(parts::Sh1106::kContrastNormal));
    CHECK(bench.display.awake());
    CHECK(int(bench.chip.contrast) == parts::Sh1106::kContrastNormal);
    CHECK(pixels_off_from(bench.chip, framebuffer) == 0);
}

TEST_CASE("sh1106: a frame sent to a sleeping panel waits for the wake") {
    Bench bench;
    const Framebuffer framebuffer = scattered();
    REQUIRE(bench.display.begin() == Status::Ok);
    REQUIRE(bench.display.sleep());

    REQUIRE(bench.display.present(framebuffer.data()));
    CHECK(bench.chip.lit_pixels() == 0);

    REQUIRE(bench.display.wake());
    CHECK(pixels_off_from(bench.chip, framebuffer) == 0);
}

TEST_CASE("sh1106: a panel strapped to the alternate address is found there") {
    Bench bench;
    bench.chip.bus_address = parts::Sh1106::kAddressAlternate;

    REQUIRE(bench.display.begin() == Status::Ok);
    CHECK(int(bench.display.address()) == 0x3D);
    REQUIRE(bench.display.present(scattered().data()));
    CHECK(pixels_off_from(bench.chip, scattered()) == 0);
}

TEST_CASE("sh1106: a magnetometer at the primary address is not taken for the panel" *
          doctest::test_suite("main")) {
    models::Sh1106 chip;
    chip.bus_address = parts::Sh1106::kAddressAlternate;
    BusWithMagnetometer bus{chip};
    parts::Sh1106 display{bus};

    REQUIRE(display.begin() == Status::Ok);
    REQUIRE(display.present(scattered().data()));

    CHECK(int(display.address()) == 0x3D);
    CHECK(pixels_off_from(chip, scattered()) == 0);
    CHECK(bus.magnetometer_registers_written == 0);
}

TEST_CASE("sh1106: a panel that restarts with the display on is still found") {
    for (int low_bits : {0x00, 0x08}) {
        CAPTURE(low_bits);
        Bench bench;
        bench.chip.status_low_bits = static_cast<uint8_t>(low_bits);
        REQUIRE(bench.display.begin() == Status::Ok);
        REQUIRE(bench.chip.display_on);

        CHECK(bench.display.begin() == Status::Ok);
    }
}

TEST_CASE("sh1106: a bus with no panel on it is down, and every call says so") {
    Bench bench;
    bench.chip.answers = false;

    CHECK(bench.display.begin() == Status::Down);
    CHECK_FALSE(bench.display.present(scattered().data()));
    CHECK_FALSE(bench.display.set_contrast(1));
    CHECK_FALSE(bench.display.sleep());
    CHECK_FALSE(bench.display.wake());
}

TEST_CASE("sh1106: no framebuffer is not a blank one") {
    Bench bench;
    REQUIRE(bench.display.begin() == Status::Ok);
    REQUIRE(bench.display.present(scattered().data()));

    CHECK_FALSE(bench.display.present(nullptr));
    CHECK(pixels_off_from(bench.chip, scattered()) == 0);
}

TEST_CASE("sh1106: a write lost anywhere in a frame is reported, and the next frame is whole") {
    constexpr int kWritesInFrame = 8 * (1 + 128 / 32);
    for (int lost = 0; lost < kWritesInFrame; lost++) {
        CAPTURE(lost);
        Bench bench;
        REQUIRE(bench.display.begin() == Status::Ok);
        bench.chip.writes_until_refusal = lost;

        CHECK_FALSE(bench.display.present(scattered().data()));
        REQUIRE(bench.display.present(scattered().data()));
        CHECK(pixels_off_from(bench.chip, scattered()) == 0);
    }
}

TEST_CASE("sh1106: a panel that lost power comes back dimmed and asleep as it was") {
    Bench bench;
    REQUIRE(bench.display.begin() == Status::Ok);
    REQUIRE(bench.display.set_contrast(parts::Sh1106::kContrastDimmed));
    REQUIRE(bench.display.sleep());

    bench.chip.answers = false;
    CHECK_FALSE(bench.display.present(scattered().data()));
    bench.chip.power_on_reset();
    bench.chip.answers = true;

    REQUIRE(bench.display.present(scattered().data()));
    CHECK_FALSE(bench.chip.display_on);
    CHECK(int(bench.chip.contrast) == parts::Sh1106::kContrastDimmed);

    REQUIRE(bench.display.wake());
    CHECK(pixels_off_from(bench.chip, scattered()) == 0);
}
