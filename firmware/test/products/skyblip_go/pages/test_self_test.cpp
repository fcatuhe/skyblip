#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/self_test.h"
#include "test/support/glass_text.h"

using namespace skyblip::go;

namespace {

using skyblip::reads_at;
using skyblip::reads_in;
using skyblip::ui::kCellWidth;

bool reads_right_aligned(const Glass& canvas, int y, const char* text) {
    return reads_at(canvas, kSelfTestRightX - static_cast<int>(std::strlen(text)) * kCellWidth, y,
                    text);
}

bool row_reads(const Glass& canvas, int row, const char* verdict) {
    return reads_right_aligned(canvas, self_test_row_y(row), verdict);
}

SelfTestSnapshot page(const SelfTestPart* parts, int count, bool flyable) {
    SelfTestSnapshot snapshot;
    snapshot.address = skyblip::settings::address_of(0x5B7E);
    snapshot.reset_reason = "WATCHDOG";
    snapshot.parts = parts;
    snapshot.part_count = count;
    snapshot.flyable = flyable;
    return snapshot;
}

}

TEST_CASE("self-test page: every part on the page carries its own verdict") {
    const SelfTestPart parts[] = {
        {"RADIO", PartState::Pass},
        {"GNSS", PartState::Fail},
        {"BARO", PartState::Absent},
    };
    Glass canvas;
    draw_self_test(canvas, page(parts, 3, false));

    CHECK(row_reads(canvas, 0, "PASS"));
    CHECK(row_reads(canvas, 1, "FAIL"));
    CHECK(row_reads(canvas, 2, "NOT FOUND"));

    CHECK_FALSE(row_reads(canvas, 2, "FAIL"));
    CHECK_FALSE(row_reads(canvas, 0, "FAIL"));
}

TEST_CASE("self-test page: the page says whether the device may fly, in one word" *
          doctest::test_suite("main")) {
    const SelfTestPart ok[] = {{"RADIO", PartState::Pass}};
    Glass ready;
    draw_self_test(ready, page(ok, 1, true));

    const SelfTestPart bad[] = {{"RADIO", PartState::Fail}};
    Glass grounded;
    draw_self_test(grounded, page(bad, 1, false));

    CHECK(reads_in(ready, "PASS", 100, 36, 200, 200, 1, false));
    CHECK(reads_in(grounded, "FAIL", 100, 36, 200, 200, 1, false));
    CHECK_FALSE(reads_in(ready, "FAIL", 100, 36, 200, 200, 1, false));
    CHECK(grounded.count_black() > 200);
    CHECK(ready.count_black() > 200);
}

TEST_CASE("self-test page: the reset reason and the identity share the header") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}};
    Glass canvas;
    draw_self_test(canvas, page(parts, 1, true));
    CHECK(reads_right_aligned(canvas, kSelfTestHeaderY, "WATCHDOG"));

    SelfTestSnapshot other = page(parts, 1, true);
    other.reset_reason = "POWER ON";
    Glass fresh;
    draw_self_test(fresh, other);
    CHECK(reads_right_aligned(fresh, kSelfTestHeaderY, "POWER ON"));
    CHECK_FALSE(reads_right_aligned(fresh, kSelfTestHeaderY, "WATCHDOG"));
}

TEST_CASE("self-test page: a full inventory still fits the glass") {
    SelfTestPart parts[kSelfTestRows];
    for (int i = 0; i < kSelfTestRows; i++) {
        parts[i].name = "PART";
        parts[i].state = PartState::Pass;
    }
    Glass canvas;
    draw_self_test(canvas, page(parts, kSelfTestRows, true));

    CHECK(self_test_row_y(kSelfTestRows - 1) + 7 < Glass::kHeight);
    CHECK(row_reads(canvas, kSelfTestRows - 1, "PASS"));

    int footer_ink = 0;
    for (int y = self_test_row_y(kSelfTestRows - 1) + 8; y < Glass::kHeight; y++)
        for (int x = 0; x < Glass::kWidth; x++) footer_ink += canvas.get_pixel(x, y) ? 1 : 0;
    CHECK(footer_ink > 100);
}

TEST_CASE("self-test page: the cell's voltage is on the page when there is a gauge to read") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}};
    SelfTestSnapshot with = page(parts, 1, true);
    with.battery_valid = true;
    with.battery_mv = 4050;

    Glass canvas;
    draw_self_test(canvas, with);
    Glass without;
    draw_self_test(without, page(parts, 1, true));
    CHECK(canvas.count_black() > without.count_black());
}

namespace {

int detail_x(const char* name) {
    return kSelfTestLeftX + (static_cast<int>(std::strlen(name)) + 1) * kCellWidth;
}

}

TEST_CASE("self-test page: a part that could be two parts says which one it is") {
    SelfTestPart parts[] = {
        {"BARO", PartState::Pass, "76"},
        {"PANEL", PartState::Pass, "D67/1942"},
        {"HAPTIC", PartState::Pass, "DRV2605"},
    };
    Glass canvas;
    draw_self_test(canvas, page(parts, 3, true));

    CHECK(reads_at(canvas, detail_x("BARO"), self_test_row_y(0), "76"));
    CHECK(reads_at(canvas, detail_x("PANEL"), self_test_row_y(1), "D67/1942"));
    CHECK(reads_at(canvas, detail_x("HAPTIC"), self_test_row_y(2), "DRV2605"));
    CHECK(row_reads(canvas, 0, "PASS"));
    CHECK(row_reads(canvas, 1, "PASS"));
    CHECK(row_reads(canvas, 2, "PASS"));
}

TEST_CASE("self-test page: a row with no detail is the row it always was") {
    const SelfTestPart plain[] = {{"RADIO", PartState::Pass}};
    Glass without;
    draw_self_test(without, page(plain, 1, true));

    SelfTestPart detailed[] = {{"RADIO", PartState::Pass, "1262"}};
    Glass with;
    draw_self_test(with, page(detailed, 1, true));

    CHECK(row_reads(without, 0, "PASS"));
    CHECK(reads_at(without, kSelfTestLeftX, self_test_row_y(0), "RADIO"));
    CHECK_FALSE(reads_at(without, detail_x("RADIO"), self_test_row_y(0), "1262"));
    CHECK(reads_at(with, detail_x("RADIO"), self_test_row_y(0), "1262"));
}

TEST_CASE("self-test page: a row says how its part works now, and NO TX when it stops a burst") {
    SelfTestPart parts[] = {
        {"RADIO", PartState::Pass, "SX1262", "CCA OK"},
        {"GNSS", PartState::Pass, "L76K", "NO PPS", true},
    };
    Glass canvas;
    draw_self_test(canvas, page(parts, 2, true));

    const int now_x = detail_x("RADIO") + 7 * kCellWidth;
    CHECK(reads_at(canvas, now_x, self_test_row_y(0), "CCA OK"));
    CHECK(row_reads(canvas, 0, "PASS"));
    CHECK(reads_at(canvas, detail_x("GNSS") + 5 * kCellWidth, self_test_row_y(1), "NO PPS"));
    CHECK(row_reads(canvas, 1, kSelfTestNoTxVerdict));
}

TEST_CASE("self-test page: the radio reads CCA OK while it listens, NO CCA once it does not") {
    skyblip::timing::Requirements met{};
    met.radio = true;
    CHECK(std::string(radio_word(met)) == "CCA OK");
    met.radio = false;
    CHECK(std::string(radio_word(met)) == "NO CCA");
}

TEST_CASE("self-test page: the receiver reads its rate, or the first of its requirements unmet") {
    skyblip::timing::Requirements met{};
    met.receiver = met.fix = met.utc = met.pps = true;
    skyblip::ports::GnssHealth health{};
    health.rate_held = true;
    health.config_stage = skyblip::ports::GnssConfigStage::Ready;
    CHECK(std::string(receiver_word(met, health)) == "2 HZ");
    met.pps = false;
    CHECK(std::string(receiver_word(met, health)) == "NO PPS");
    met.utc = false;
    CHECK(std::string(receiver_word(met, health)) == "NO UTC");
    met.fix = false;
    CHECK(std::string(receiver_word(met, health)) == "NO FIX");
    met.receiver = false;
    CHECK(std::string(receiver_word(met, health)) == "STAMP");
    health.rate_held = false;
    CHECK(std::string(receiver_word(met, health)) == "1 HZ");
    health.config_stage = skyblip::ports::GnssConfigStage::Degraded;
    CHECK(std::string(receiver_word(met, health)) == "DEGRADED");
}

TEST_CASE("self-test page: the bus scan is a row of its own, addresses and no verdict") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}, {"BARO", PartState::Pass, "76"}};
    const uint8_t found[] = {0x28, 0x51, 0x5A, 0x76};
    const char* const roles[] = {"IMU", "RTC", "HAPTIC", "BARO"};
    SelfTestSnapshot snapshot = page(parts, 2, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 4;

    Glass canvas;
    draw_self_test(canvas, snapshot);

    CHECK(reads_at(canvas, kSelfTestLeftX, self_test_row_y(2), "I2C IMU RTC HAPTIC BARO"));
    CHECK_FALSE(row_reads(canvas, 2, "PASS"));
    CHECK_FALSE(row_reads(canvas, 2, "FAIL"));
    CHECK_FALSE(row_reads(canvas, 2, "NOT FOUND"));
}

TEST_CASE("self-test page: an address the board cannot account for reads as its hex") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}};
    const uint8_t found[] = {0x3C, 0x51};
    const char* const roles[] = {nullptr, "RTC"};
    SelfTestSnapshot snapshot = page(parts, 1, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 2;

    Glass canvas;
    draw_self_test(canvas, snapshot);

    CHECK(reads_at(canvas, kSelfTestLeftX, self_test_row_y(1), "I2C 3C RTC"));
}

TEST_CASE("self-test page: the bus row stops at the width of a row rather than running off it") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}};
    const uint8_t found[] = {0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F};
    const char* const roles[] = {"HAPTIC", "HAPTIC", "HAPTIC", "HAPTIC",
                                 "HAPTIC", "HAPTIC", "HAPTIC", "HAPTIC"};
    SelfTestSnapshot snapshot = page(parts, 1, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 8;

    Glass canvas;
    draw_self_test(canvas, snapshot);

    for (int y = self_test_row_y(1); y < self_test_row_y(1) + 7; y++)
        for (int x = kSelfTestRightX; x < kGlassWidth; x++) CHECK_FALSE(canvas.get_pixel(x, y));
}

TEST_CASE("self-test page: the inventory a real unit reports fits with the bus row on it") {
    SelfTestPart parts[kSelfTestRows - 1];
    for (int i = 0; i < kSelfTestRows - 1; i++) {
        parts[i].name = "PART";
        parts[i].state = PartState::Pass;
    }
    const uint8_t found[] = {0x28, 0x51, 0x5A, 0x76};
    const char* const roles[] = {"IMU", "RTC", "HAPTIC", "BARO"};
    SelfTestSnapshot snapshot = page(parts, kSelfTestRows - 1, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 4;
    snapshot.battery_valid = true;
    snapshot.battery_mv = 4050;

    Glass canvas;
    draw_self_test(canvas, snapshot);

    CHECK(reads_at(canvas, kSelfTestLeftX, self_test_row_y(kSelfTestRows - 1),
                   "I2C IMU RTC HAPTIC BARO"));
    CHECK(self_test_row_y(kSelfTestRows - 1) + 7 < Glass::kHeight);

    int footer_ink = 0;
    for (int y = self_test_row_y(kSelfTestRows - 1) + 8; y < Glass::kHeight; y++)
        for (int x = 0; x < Glass::kWidth; x++) footer_ink += canvas.get_pixel(x, y) ? 1 : 0;
    CHECK(footer_ink > 100);
}

TEST_CASE(
    "self-test page: a unit that last went dark on a flat cell says so beside the cell's voltage") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}};
    const int footer_y = self_test_row_y(1) + kSelfTestDividerGap + kSelfTestFooterGap;
    SelfTestSnapshot snapshot = page(parts, 1, true);
    snapshot.battery_valid = true;
    snapshot.battery_mv = 4050;
    snapshot.went_dark_flat = true;
    Glass canvas;
    draw_self_test(canvas, snapshot);
    CHECK(reads_at(canvas, kSelfTestLeftX, footer_y, "BAT 4.05 V WAS EMPTY"));

    snapshot.flyable = false;
    Glass grounded;
    draw_self_test(grounded, snapshot);
    CHECK(reads_at(grounded, kSelfTestLeftX, footer_y, "BAT 4.05 V WAS EMPTY"));

    snapshot.flyable = true;
    snapshot.went_dark_flat = false;
    Glass ordinary;
    draw_self_test(ordinary, snapshot);
    CHECK(reads_at(ordinary, kSelfTestLeftX, footer_y, "BAT 4.05 V"));
    CHECK_FALSE(reads_at(ordinary, kSelfTestLeftX, footer_y, "BAT 4.05 V WAS EMPTY"));
}

TEST_CASE(
    "self-test page: a paired Go with no aircraft address either side lists the warning under the "
    "bus") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}, {"BARO", PartState::Pass, "76"}};
    const uint8_t found[] = {0x76};
    const char* const roles[] = {"BARO"};
    SelfTestSnapshot snapshot = page(parts, 2, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 1;

    Glass without;
    draw_self_test(without, snapshot);
    CHECK_FALSE(
        reads_at(without, kSelfTestLeftX, self_test_row_y(3), kSelfTestAircraftAddressName));

    snapshot.aircraft_address_warning = true;
    Glass with;
    draw_self_test(with, snapshot);
    CHECK(reads_at(with, kSelfTestLeftX, self_test_row_y(3), kSelfTestAircraftAddressName));
    CHECK(row_reads(with, 3, kSelfTestUnsetVerdict));
    CHECK(reads_at(with, kSelfTestLeftX, self_test_row_y(2), "I2C BARO"));
}

TEST_CASE("self-test page: a paired Go lists its Bravo by tag under the bus, and how it is heard") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}, {"LINK", PartState::Pass, "BLE"}};
    const uint8_t found[] = {0x76};
    const char* const roles[] = {"BARO"};
    SelfTestSnapshot snapshot = page(parts, 2, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 1;
    snapshot.bravo_tag = 0x3F2A;

    Glass unpaired;
    draw_self_test(unpaired, snapshot);
    CHECK_FALSE(reads_at(unpaired, kSelfTestLeftX, self_test_row_y(3), "BRAVO 3F2A"));

    struct Row {
        skyblip::comms::BravoState state;
        const char* verdict;
    };
    for (const Row row : {Row{skyblip::comms::BravoState::Waiting, "NO LINK"},
                          Row{skyblip::comms::BravoState::Live, "ON"},
                          Row{skyblip::comms::BravoState::CellLow, "ON"},
                          Row{skyblip::comms::BravoState::Untimed, "ON"},
                          Row{skyblip::comms::BravoState::FindsFix, "NO FIX"},
                          Row{skyblip::comms::BravoState::LinkDown, "NO LINK"},
                          Row{skyblip::comms::BravoState::ReceiverDown, "RX DOWN"},
                          Row{skyblip::comms::BravoState::GpsOff, "GPS OFF"},
                          Row{skyblip::comms::BravoState::NoUtc, "NO SIGNAL"}}) {
        CAPTURE(row.verdict);
        snapshot.bravo = row.state;
        Glass canvas;
        draw_self_test(canvas, snapshot);
        CHECK(reads_at(canvas, kSelfTestLeftX, self_test_row_y(3), "BRAVO 3F2A"));
        CHECK(row_reads(canvas, 3, row.verdict));
    }
}

TEST_CASE("self-test page: an unsupported Bravo link reads UPDATE and a narrow link NO LINK") {
    const SelfTestPart parts[] = {{"RADIO", PartState::Pass}, {"LINK", PartState::Pass, "BLE"}};
    const uint8_t found[] = {0x76};
    const char* const roles[] = {"BARO"};
    SelfTestSnapshot snapshot = page(parts, 2, true);
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 1;
    snapshot.bravo_tag = 0x3F2A;
    snapshot.bravo = skyblip::comms::BravoState::LinkDown;
    snapshot.bravo_link = BravoLink::Unsupported;
    Glass unsupported;
    draw_self_test(unsupported, snapshot);
    CHECK(row_reads(unsupported, 3, "UPDATE"));
    snapshot.bravo_link = BravoLink::Narrow;
    Glass narrow;
    draw_self_test(narrow, snapshot);
    CHECK(row_reads(narrow, 3, "NO LINK"));
}

TEST_CASE(
    "self-test page: the aircraft-address warning takes the Bravo row unless it is lost or "
    "waiting") {
    const SelfTestPart parts[kSelfTestRows - 2] = {};
    SelfTestSnapshot snapshot = page(parts, kSelfTestRows - 2, true);
    const uint8_t found[] = {0x76};
    const char* const roles[] = {"BARO"};
    snapshot.i2c_addresses = found;
    snapshot.i2c_roles = roles;
    snapshot.i2c_address_count = 1;
    snapshot.bravo_tag = 0x3F2A;
    snapshot.aircraft_address_warning = true;
    const int last = kSelfTestRows - 1;

    snapshot.bravo = skyblip::comms::BravoState::Live;
    Glass live;
    draw_self_test(live, snapshot);
    CHECK(reads_at(live, kSelfTestLeftX, self_test_row_y(last), kSelfTestAircraftAddressName));
    CHECK(row_reads(live, last, kSelfTestUnsetVerdict));

    snapshot.bravo = skyblip::comms::BravoState::NoUtc;
    Glass lost;
    draw_self_test(lost, snapshot);
    CHECK(reads_at(lost, kSelfTestLeftX, self_test_row_y(last), "BRAVO 3F2A"));
    CHECK(row_reads(lost, last, "NO SIGNAL"));

    snapshot.bravo = skyblip::comms::BravoState::WaitingUtc;
    Glass waiting;
    draw_self_test(waiting, snapshot);
    CHECK(reads_at(waiting, kSelfTestLeftX, self_test_row_y(last), "BRAVO 3F2A"));
    CHECK(row_reads(waiting, last, "NO SIGNAL"));
}

TEST_CASE("self-test page: a scanned silent bus prints I2C NONE and a failure line fits below it") {
    SelfTestPart parts[kSelfTestRows - 2]{};
    for (int i = 0; i < kSelfTestRows - 2; i++) {
        parts[i].name = "PART";
        parts[i].state = PartState::Pass;
    }
    SelfTestSnapshot snapshot = page(parts, kSelfTestRows - 2, false);
    snapshot.i2c_scanned = true;
    snapshot.failure = "BARO NO ACK 76/77";

    Glass canvas;
    draw_self_test(canvas, snapshot);

    CHECK(reads_at(canvas, kSelfTestLeftX, self_test_row_y(kSelfTestRows - 2), "I2C NONE"));
    CHECK(
        reads_at(canvas, kSelfTestLeftX, self_test_row_y(kSelfTestRows - 1), "BARO NO ACK 76/77"));
}

TEST_CASE("self-test page: a failure line longer than a row clips inside the margin") {
    const SelfTestPart parts[] = {{"BARO", PartState::Fail}};
    SelfTestSnapshot snapshot = page(parts, 1, false);
    snapshot.failure = "0123456789012345678901234567890123456789";

    Glass canvas;
    draw_self_test(canvas, snapshot);

    for (int y = self_test_row_y(1); y < self_test_row_y(1) + 7; y++)
        for (int x = kSelfTestRightX; x < kGlassWidth; x++) CHECK_FALSE(canvas.get_pixel(x, y));
}
