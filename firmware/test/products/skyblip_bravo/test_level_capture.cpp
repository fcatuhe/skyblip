#include <cstdint>
#include <vector>

#include "core/diagnostics/payload.h"
#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/diagnostics_corpus.h"
#include "test/support/diagnostics_read.h"
#include "test/support/diagnostics_taps.h"

using namespace skyblip;

namespace {

constexpr uint32_t kPlaced = 0x4CA2B1;
constexpr uint32_t kModeSOnly = 0x3C4B12;
constexpr uint32_t kOwnAddress = 0x3A4B5C;
constexpr double kNorthM = 3000;
constexpr int8_t kLevelDbm = -71;
constexpr uint16_t kAverageRaw = 171;
constexpr uint8_t kLqiRaw = 37;

void arm(BravoRig& rig, diagnostics::Profile profile = diagnostics::Profile::ModeS) {
    rig.product.diagnostics().arm(profile);
    rig.run_for(100);
    REQUIRE(rig.product.capture().capturing());
}

std::vector<diagnostics::Level> levels_of(const std::vector<diagnostics::Record>& records) {
    std::vector<diagnostics::Level> out;
    for (const diagnostics::Record& record : records) {
        diagnostics::Level level{};
        if (diagnostics::read(record, level)) out.push_back(level);
    }
    return out;
}

void hear(BravoRig& rig, const AdsbAir& air, int8_t rssi_dbm = kLevelDbm) {
    rig.platform.radio().receive_air(air.chips, sizeof(air.chips), rssi_dbm, kAverageRaw, kLqiRaw);
    rig.step();
}

void place(BravoRig& rig, uint32_t address = kPlaced) {
    const double latitude = kFixLatitude1e7 / 1e7 + kNorthM / 111320.0;
    const double longitude = kFixLongitude1e7 / 1e7;
    for (const bool odd : {false, true})
        hear(rig, adsb_air(adsb::airborne_position(address, 0, latitude, longitude, odd, 1800)),
             -70);
}

adsb::Squitter target_state(uint32_t address) {
    adsb::Squitter frame = adsb::squitter(address, 5, 29);
    adsb::seal(frame.bytes);
    return frame;
}

}

TEST_CASE("bravo level: a mode_s capture records every level the part gives, with the distance" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    hear(rig, mode_s_air(adsb::all_call(kPlaced, 5)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 3);
    const diagnostics::Level& squitter = levels[1];
    CHECK(squitter.address == kPlaced);
    CHECK(squitter.downlink_format == 17);
    CHECK(squitter.rssi_high_raw == 140);
    CHECK(squitter.rssi_avg_raw == kAverageRaw);
    CHECK(squitter.lqi_raw == kLqiRaw);
    CHECK(squitter.frames_in_read == 1);
    CHECK(squitter.placed);
    CHECK(squitter.ground_m == doctest::Approx(kNorthM).epsilon(0.01));
    CHECK(squitter.up_valid);
    CHECK(squitter.up_from_pressure);
    CHECK_FALSE(squitter.by_parity);
    CHECK_FALSE(squitter.own);
    const diagnostics::Level& acquisition = levels[2];
    CHECK(acquisition.downlink_format == 11);
    CHECK(acquisition.rssi_high_raw == 142);
    CHECK_FALSE(acquisition.by_parity);
    CHECK(acquisition.placed);
    CHECK(acquisition.ground_m == doctest::Approx(kNorthM).epsilon(0.01));
}

TEST_CASE("bravo level: a squitter is placed by the position it carries, the first half by none") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 2);
    CHECK_FALSE(levels[0].placed);
    CHECK_FALSE(levels[0].up_valid);
    CHECK(levels[1].placed);
}

TEST_CASE("bravo level: a reply believed by its parity is flagged, and placed like its aircraft") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    rig.hear_mode_s(adsb::altitude_reply(kPlaced, 1800));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 3);
    CHECK(levels[2].downlink_format == 4);
    CHECK(levels[2].by_parity);
    CHECK(levels[2].placed);
    CHECK(levels[2].up_m == levels[1].up_m);
}

TEST_CASE("bravo level: a Mode S-only reply carries its height above own pressure altitude") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    REQUIRE(rig.state().own.pressure_altitude_valid);
    arm(rig);
    rig.hear_mode_s(adsb::all_call(kModeSOnly, 5));
    rig.hear_mode_s(adsb::altitude_reply(kModeSOnly, 2500));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 2);
    CHECK_FALSE(levels[0].placed);
    CHECK_FALSE(levels[0].up_valid);
    CHECK_FALSE(levels[1].placed);
    REQUIRE(levels[1].up_valid);
    CHECK(levels[1].up_from_pressure);
    const int32_t expected_m = 762 - rig.state().own.pressure_altitude_mm / 1000;
    CHECK(levels[1].up_m == doctest::Approx(expected_m).epsilon(0.02));
}

TEST_CASE("bravo level: the own aircraft's frames are recorded and flagged, each one") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.product.settings().aircraft_address = kOwnAddress;
    rig.seconds_with_fix(3);
    arm(rig);
    for (int i = 0; i < 4; i++) rig.hear_mode_s(adsb::all_call(kOwnAddress, 5), -12);
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 4);
    for (const diagnostics::Level& level : levels) {
        CHECK(level.own);
        CHECK(level.rssi_high_raw == 24);
    }
}

TEST_CASE("bravo level: only the newest frame of a read has a level, and it says how many shared") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    const AdsbAir first = mode_s_air(adsb::all_call(kModeSOnly, 5));
    const AdsbAir second = mode_s_air(adsb::all_call(kPlaced, 5));
    rig.platform.radio().receive_air(first.chips, sizeof(first.chips), -80);
    rig.platform.radio().receive_air(second.chips, sizeof(second.chips), -60);
    rig.platform.radio().rssi_high_raw = 121;
    rig.step();
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 1);
    CHECK(levels[0].address == kPlaced);
    CHECK(levels[0].frames_in_read == 2);
    CHECK(levels[0].rssi_high_raw == 121);
}

TEST_CASE("bravo level: a full capture records no level, and context once a second") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig, diagnostics::Profile::Full);
    place(rig);
    rig.seconds_with_fix(5);
    const std::vector<diagnostics::Record> records = stop(rig);

    CHECK(count_of(records, diagnostics::Type::Level) == 0);
    CHECK(count_of(records, diagnostics::Type::Adsb) > 0);
    CHECK(count_of(records, diagnostics::Type::Receiver) >= 5);
}

TEST_CASE("bravo level: a mode_s capture keeps its context to one record of each every 10 s") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    rig.seconds_with_fix(25);
    const std::vector<diagnostics::Record> records = stop(rig);

    CHECK(count_of(records, diagnostics::Type::Receiver) == 3);
    CHECK(count_of(records, diagnostics::Type::Screening) == 3);
    CHECK(count_of(records, diagnostics::Type::Framing) == 3);
    CHECK(count_of(records, diagnostics::Type::Reception) == 3);
    CHECK(count_of(records, diagnostics::Type::Drain) == 0);
    CHECK(count_of(records, diagnostics::Type::Adsb) == 0);
    CHECK(count_of(records, diagnostics::Type::Traffic) == 0);
    CHECK(count_of(records, diagnostics::Type::Flight) >= 25);
    std::vector<diagnostics::Screening> screenings;
    for (const diagnostics::Record& record : records) {
        diagnostics::Screening screening{};
        if (diagnostics::read(record, screening)) screenings.push_back(screening);
    }
    REQUIRE(screenings.size() == 3);
    CHECK(screenings[1].fifo_peak_frames >= 1);
}

TEST_CASE("bravo level: a squitter of a type the decoder skips still gets its level") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    hear(rig, adsb_air(target_state(kPlaced)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 3);
    CHECK(levels[2].downlink_format == 17);
    CHECK(levels[2].placed);
    CHECK_FALSE(levels[2].by_parity);
    CHECK(rig.product.adsb().unsupported() == 1);
}

TEST_CASE("bravo level: an all-call answering a radar sends its address in clear, so no parity") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    hear(rig, mode_s_air(adsb::all_call(kPlaced, 5, 7)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 3);
    CHECK(levels[2].downlink_format == 11);
    CHECK_FALSE(levels[2].by_parity);
    CHECK(levels[2].placed);
}

TEST_CASE("bravo level: the emitter an identification gives rides on every later level") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    hear(rig, adsb_air(adsb::identification(kPlaced, 5, 4, 3, "AFR123")));
    hear(rig, mode_s_air(adsb::all_call(kPlaced, 5)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 2);
    CHECK(levels[1].emitter == (4 << 3 | 3));
}

TEST_CASE("bravo level: a position older than 3 s places nothing, the frame is still recorded") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    place(rig);
    rig.seconds_with_fix(4);
    hear(rig, mode_s_air(adsb::all_call(kPlaced, 5)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 3);
    CHECK_FALSE(levels[2].placed);
    CHECK_FALSE(levels[2].up_valid);
}

TEST_CASE("bravo level: an own fix older than 3 s places nothing either") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    rig.run_for(3500);
    place(rig);
    REQUIRE(rig.state().own.fix_valid);
    REQUIRE(rig.state().traffic.find(adsl::kAddressTableIcao, kPlaced) >= 0);
    hear(rig, mode_s_air(adsb::all_call(kPlaced, 5)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 3);
    CHECK_FALSE(levels[2].placed);
}

TEST_CASE("bravo level: a DF18 CF 1 frame does not borrow an ICAO transponder emitter category") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(3);
    arm(rig);
    hear(rig, adsb_air(adsb::identification(kPlaced, 5, 4, 3, "AFR123")));
    hear(rig, adsb_air(adsb::non_transponder(
                  adsb::airborne_position(kPlaced, 0, kFixLatitude1e7 / 1e7 + 0.02,
                                          kFixLongitude1e7 / 1e7, false, 1800),
                  1)));
    const std::vector<diagnostics::Level> levels = levels_of(stop(rig));

    REQUIRE(levels.size() == 2);
    CHECK(levels[0].downlink_format == 17);
    CHECK(levels[0].emitter == ((4 << 3) | 3));
    CHECK(levels[1].downlink_format == 18);
    CHECK(levels[1].emitter == 0);
}
