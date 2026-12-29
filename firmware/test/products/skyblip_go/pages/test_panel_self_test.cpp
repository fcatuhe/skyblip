#include "doctest/doctest.h"
#include "products/skyblip_go/pages/self_test.h"
#include "test/support/glass_text.h"
#include "test/support/menu_rig.h"
#include "test/support/product_rig.h"
#include "ui/widgets/wordmark.h"

using namespace skyblip;

TEST_CASE("product: a device that can fly keeps the self test off the glass at boot") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.platform.chips().epd.present_count == 0);
    CHECK(rig.self_test_page().count_black() > 200);

    rig.run(0, 2000);
    CHECK(rig.product.screen().page() == go::Page::Radar);
    CHECK(rig.platform.chips().epd.present_count == 2);
}

TEST_CASE("product: the self-test page reaches the panel before anything refuses") {
    constexpr ports::Capabilities kNoGnss = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Gnss));
    Rig rig{kNoGnss};
    CHECK(rig.setup() == Status::Down);
    CHECK_FALSE(rig.product.flyable());
    CHECK(rig.product.board().inventory().i2c_count > 0);

    CHECK(rig.platform.chips().epd.present_count == 1);
    CHECK(rig.platform.chips().epd.last_full);
    CHECK(rig.platform.chips().epd.framebuffer().count_black() ==
          rig.self_test_page().count_black());
    CHECK(rig.self_test_page().count_black() > 200);

    rig.run(0, 20000);
    CHECK(rig.platform.chips().epd.present_count == 1);
    CHECK_FALSE(rig.state().started);
}

TEST_CASE("product: the self-test page names the part, not just the failure") {
    constexpr ports::Capabilities kNoGnss = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Gnss));
    Rig missing{kNoGnss};
    REQUIRE(missing.setup() == Status::Down);

    Rig whole;
    REQUIRE(whole.setup() == Status::Ok);

    const go::Glass& bad = missing.self_test_page();
    const go::Glass& good = whole.self_test_page();
    int row_difference = 0;
    for (int y = go::self_test_row_y(1); y < go::self_test_row_y(1) + 8; y++)
        for (int x = 0; x < go::kGlassWidth; x++)
            row_difference += bad.get_pixel(x, y) != good.get_pixel(x, y) ? 1 : 0;
    CHECK(row_difference > 0);

    int radio_difference = 0;
    for (int y = go::self_test_row_y(0); y < go::self_test_row_y(0) + 8; y++)
        for (int x = 0; x < go::kGlassWidth; x++)
            radio_difference += bad.get_pixel(x, y) != good.get_pixel(x, y) ? 1 : 0;
    CHECK(radio_difference == 0);
}

TEST_CASE("product: the self-test page carries what the probes found, not what was expected" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    open_menu(rig);

    const go::SelfTestPart* barometer = nullptr;
    const go::SelfTestPart* haptic = nullptr;
    const go::SelfTestPart* radio = nullptr;
    for (int i = 0; i < go::kSelfTestPartCount; i++) {
        const go::SelfTestPart& row = rig.product.self_test().parts[i];
        if (go::kSelfTestParts[i].capability == ports::Capability::Barometer) barometer = &row;
        if (go::kSelfTestParts[i].capability == ports::Capability::Haptic) haptic = &row;
        if (go::kSelfTestParts[i].capability == ports::Capability::Rf) radio = &row;
    }
    REQUIRE(barometer != nullptr);
    REQUIRE(haptic != nullptr);
    REQUIRE(radio != nullptr);

    REQUIRE(barometer->detail != nullptr);
    CHECK(std::string(barometer->detail) == "BME280 76");
    REQUIRE(haptic->detail != nullptr);
    CHECK(std::string(haptic->detail) == "DRV2605");
    REQUIRE(radio->detail != nullptr);
    CHECK(std::string(radio->detail) == "SX1262");
}

TEST_CASE("product: every row on the self-test page names its part, inside the width of a row") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);

    constexpr size_t kRowCells = go::kSelfTestRowCells;
    for (int i = 0; i < go::kSelfTestPartCount; i++) {
        const go::SelfTestPart& row = rig.product.self_test().parts[i];
        REQUIRE(row.detail != nullptr);
        CHECK(std::string(row.detail).size() > 0);
        const size_t cells = std::string(row.name).size() + std::string(row.detail).size() +
                             std::string("NOT FOUND").size() + 2;
        CHECK(cells <= kRowCells);
    }
}

TEST_CASE("product: the parts this firmware never drives are named on the bus row") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    open_menu(rig);

    CHECK(reads_at(rig.self_test_page(), go::kSelfTestLeftX,
                   go::self_test_row_y(go::kSelfTestPartCount), "I2C IMU RTC HAPTIC BARO"));
}

TEST_CASE("product: every capability a fully fitted Go flies on has a row") {
    const uint32_t declared = static_cast<uint32_t>(go::kRequired) |
                              static_cast<uint32_t>(platform::host::Platform::kFullyFitted);
    for (int bit = 0; bit < 32; bit++) {
        const uint32_t one = 1u << bit;
        if ((declared & one) == 0) continue;
        bool on_the_page = false;
        for (int i = 0; i < go::kSelfTestPartCount; i++)
            if (static_cast<uint32_t>(go::kSelfTestParts[i].capability) == one) on_the_page = true;
        CHECK(on_the_page);
    }
}

TEST_CASE("product: an optional part nothing answered reads NOT FOUND and names the part") {
    constexpr ports::Capabilities kNoHaptic = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Haptic));
    Rig rig{kNoHaptic};
    REQUIRE(rig.setup() == Status::Ok);

    for (int i = 0; i < go::kSelfTestPartCount; i++) {
        if (go::kSelfTestParts[i].capability != ports::Capability::Haptic) continue;
        const go::SelfTestPart& row = rig.product.self_test().parts[i];
        CHECK(row.state == go::PartState::Absent);
        REQUIRE(row.detail != nullptr);
        CHECK(std::string(row.detail) == "DRV2605");
    }
}

TEST_CASE("product: a footprint nothing answered names the part and prints no address") {
    constexpr ports::Capabilities kNoBarometer = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Barometer));
    Rig rig{kNoBarometer};
    REQUIRE(rig.setup() == Status::Down);

    for (int i = 0; i < go::kSelfTestPartCount; i++) {
        if (go::kSelfTestParts[i].capability != ports::Capability::Barometer) continue;
        const go::SelfTestPart& row = rig.product.self_test().parts[i];
        CHECK(row.state == go::PartState::Fail);
        REQUIRE(row.detail != nullptr);
        CHECK(std::string(row.detail) == "BME280");
    }

    const go::Glass glass = rig.self_test_page();
    CHECK(reads_at(glass, go::kSelfTestLeftX, go::self_test_row_y(go::kSelfTestPartCount),
                   "I2C IMU RTC HAPTIC"));
    CHECK(reads_at(glass, go::kSelfTestLeftX, go::self_test_row_y(go::kSelfTestPartCount + 1),
                   "BARO NO ACK 76/77"));
}

TEST_CASE("product: a wrong barometer chip id names its address and id on the self-test glass" *
          doctest::test_suite("main")) {
    Rig rig;
    rig.platform.barometer().chip.chip_id = 0x58;
    rig.platform.barometer().chip.power_on_reset();
    REQUIRE(rig.setup() == Status::Down);
    CHECK_FALSE(rig.product.flyable());

    const go::Glass glass = rig.self_test_page();
    CHECK(reads_at(glass, go::kSelfTestLeftX, go::self_test_row_y(go::kSelfTestPartCount),
                   "I2C IMU RTC HAPTIC BARO"));
    CHECK(reads_at(glass, go::kSelfTestLeftX, go::self_test_row_y(go::kSelfTestPartCount + 1),
                   "BARO 76 ID 58 WANT 60"));
}

TEST_CASE("product: a silent sensor bus prints I2C NONE and the barometer refusal below it") {
    constexpr ports::Capabilities kNoBarometer = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Barometer));
    Rig rig{kNoBarometer};
    rig.platform.i2c_bus().answer(parts::Bhi260::kAddress, false);
    rig.platform.i2c_bus().answer(boards::t_echo_plus::kRtcAddress, false);
    rig.platform.i2c_bus().answer(parts::Drv2605::kAddress, false);
    REQUIRE(rig.setup() == Status::Down);

    const go::Glass glass = rig.self_test_page();
    CHECK(reads_at(glass, go::kSelfTestLeftX, go::self_test_row_y(go::kSelfTestPartCount),
                   "I2C NONE"));
    CHECK(reads_at(glass, go::kSelfTestLeftX, go::self_test_row_y(go::kSelfTestPartCount + 1),
                   "BARO NO ACK 76/77"));
}

TEST_CASE("product: a radio or receiver refusal names why on the last self-test row") {
    Rig dead_miso;
    dead_miso.platform.chips().radio.miso_dead = true;
    dead_miso.platform.chips().radio.miso_level = 0x00;
    REQUIRE(dead_miso.setup() == Status::Down);
    CHECK(reads_at(dead_miso.self_test_page(), go::kSelfTestLeftX,
                   go::self_test_row_y(go::kSelfTestPartCount + 1), "RADIO READ 0000 WANT A55A"));

    Rig busy_radio;
    busy_radio.platform.chips().radio.busy_stuck = true;
    REQUIRE(busy_radio.setup() == Status::Down);
    CHECK(reads_at(busy_radio.self_test_page(), go::kSelfTestLeftX,
                   go::self_test_row_y(go::kSelfTestPartCount + 1), "RADIO BUSY TIMEOUT"));

    Rig bad_cal;
    bad_cal.platform.chips().radio.fail_calibration = parts::sx1262::kErrorCrystalOscillatorStart;
    REQUIRE(bad_cal.setup() == Status::Down);
    CHECK(reads_at(bad_cal.self_test_page(), go::kSelfTestLeftX,
                   go::self_test_row_y(go::kSelfTestPartCount + 1), "RADIO INIT ERR 0020"));

    constexpr ports::Capabilities kNoGnss = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Gnss));
    Rig no_gnss{kNoGnss};
    REQUIRE(no_gnss.setup() == Status::Down);
    CHECK(reads_at(no_gnss.self_test_page(), go::kSelfTestLeftX,
                   go::self_test_row_y(go::kSelfTestPartCount + 1), "GNSS UART NOT READY"));
}
