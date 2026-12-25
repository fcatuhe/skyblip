#include <cmath>
#include <cstring>

#include "core/flight/state.h"
#include "core/model/aircraft_category.h"
#include "core/uplink/adsbfi_observation.h"
#include "core/uplink/altitude.h"
#include "core/uplink/ogn_observation.h"
#include "doctest/doctest.h"
#include "protocols/adsl/packet.h"

using namespace skyblip;
using namespace skyblip::uplink;

namespace {

constexpr uint32_t kMidnightUtcS = 1785628800;
constexpr int32_t kGeoidSeparationM = 49;
constexpr const char* kFlarmLine =
    "FLRDDF99F>APRS,qAS,EDKA:/083448h5156.01N/00112.51W'096/076/A=001302 !W56! id06DDF99F "
    "-039fpm -0.2rot 6.0dB";
constexpr const char* kAnswer =
    R"({"now":1785659690.5,"aircraft":[{"hex":"4ca123","alt_baro":12000,"alt_geom":12350,)"
    R"("gs":245.4,"track":182.3,"geom_rate":-512,"category":"A3","lat":44.8283,"lon":-0.7155,)"
    R"("seen_pos":0.4}]})";
static_assert(kMidnightUtcS % 86400 == 0);

ogn_aprs::Frame frame_at(uint8_t hh, uint8_t mm, uint8_t ss) {
    ogn_aprs::Frame frame;
    frame.hh = hh;
    frame.mm = mm;
    frame.ss = ss;
    return frame;
}

model::AircraftObservation adsbfi_at_answer(const adsbfi::Record& record) {
    return observation_of(record, kMidnightUtcS, 0, kGeoidSeparationM, kMidnightUtcS, 0);
}

uint8_t code(model::AircraftCategory category) { return static_cast<uint8_t>(category); }
uint8_t code(flight::FlightState state) { return static_cast<uint8_t>(state); }

}

TEST_CASE("ogn observation: an OGN line becomes ADS-L's units on the WGS-84 ellipsoid" *
          doctest::test_suite("main")) {
    ogn_aprs::Frame frame;
    REQUIRE(ogn_aprs::parse(kFlarmLine, std::strlen(kFlarmLine), frame) == wire::Status::Ok);
    const uint32_t now_utc_s = kMidnightUtcS + 8 * 3600 + 34 * 60 + 50;
    const model::AircraftObservation out = observation_of(frame, kGeoidSeparationM, now_utc_s, 300);
    CHECK(out.address == 0xDDF99F);
    CHECK(int(out.address_mapping_table) == int(adsl::kAddressTableFlarm));
    CHECK(out.aircraft_category == code(model::AircraftCategory::Glider));
    CHECK(out.position_valid);
    CHECK(out.latitude_1e7 == frame.latitude_1e7);
    CHECK(out.longitude_1e7 == frame.longitude_1e7);
    CHECK(out.altitude_valid);
    CHECK(out.altitude_m == 397 + kGeoidSeparationM);
    CHECK(out.speed_valid);
    CHECK(out.speed_q == 156);
    CHECK(out.track_c9 == 137);
    CHECK(out.climb_valid);
    CHECK(out.climb_e8 == -2);
    CHECK(out.turn_valid);
    CHECK(out.turn_cdps == -60);
    CHECK(out.fix_age_ms == 2300);
    CHECK_FALSE(out.no_track);
    CHECK_FALSE(out.stealth);
}

TEST_CASE("ogn observation: a height is rounded to the metre before the geoid is added") {
    for (int32_t feet = -2000; feet < 60000; feet++) {
        CAPTURE(feet);
        REQUIRE(ellipsoid_altitude_m(feet, -30) ==
                static_cast<int32_t>(std::lround(feet * 0.3048)) - 30);
    }
}

TEST_CASE("ogn observation: each OGN address type names its ADS-L table") {
    CHECK(int(ogn_address_mapping_table(0)) == int(adsl::kAddressTableRandom));
    CHECK(int(ogn_address_mapping_table(1)) == 5);
    CHECK(int(ogn_address_mapping_table(2)) == 6);
    CHECK(int(ogn_address_mapping_table(3)) == 7);
}

TEST_CASE("ogn observation: no-track and stealth travel with the aircraft") {
    ogn_aprs::Frame frame = frame_at(0, 0, 0);
    frame.no_track = true;
    CHECK(observation_of(frame, 0, kMidnightUtcS, 0).no_track);
    CHECK_FALSE(observation_of(frame, 0, kMidnightUtcS, 0).stealth);
    frame.no_track = false;
    frame.stealth = true;
    CHECK(observation_of(frame, 0, kMidnightUtcS, 0).stealth);
}

TEST_CASE("ogn observation: a fix sent before midnight and heard after it is seconds old" *
          doctest::test_suite("main")) {
    CHECK(ogn_fix_age_ms(frame_at(23, 59, 58), kMidnightUtcS + 1, 250) == 3250);
    CHECK(ogn_fix_age_ms(frame_at(0, 0, 1), kMidnightUtcS + 1, 0) == 0);
    CHECK(ogn_fix_age_ms(frame_at(0, 0, 1), kMidnightUtcS - 1, 0) == -2000);
    CHECK(ogn_fix_age_ms(frame_at(12, 0, 5), kMidnightUtcS + 43200, 0) == -5000);
    CHECK(ogn_fix_age_ms(frame_at(12, 0, 0), kMidnightUtcS, 0) == -43200000);
    CHECK(ogn_fix_age_ms(frame_at(12, 0, 1), kMidnightUtcS, 0) == 43199000);
}

TEST_CASE("feed observation: a speed without a direction is no motion, and a standstill is one") {
    ogn_aprs::Frame frame = frame_at(0, 0, 0);
    frame.speed_valid = true;
    frame.speed_kt = 40;
    CHECK_FALSE(observation_of(frame, 0, kMidnightUtcS, 0).speed_valid);
    frame.speed_kt = 0;
    CHECK(observation_of(frame, 0, kMidnightUtcS, 0).speed_valid);

    adsbfi::Record record;
    record.speed_valid = true;
    record.speed_dkt = 400;
    CHECK_FALSE(adsbfi_at_answer(record).speed_valid);
    record.speed_dkt = 0;
    CHECK(adsbfi_at_answer(record).speed_valid);
}

TEST_CASE("adsbfi observation: an adsb.fi record becomes ADS-L's units on the ellipsoid" *
          doctest::test_suite("main")) {
    uint32_t answered_utc_s = 0;
    int32_t answered_ms = 0;
    adsbfi::Record record;
    int count = 0;
    REQUIRE(adsbfi::parse_response(kAnswer, std::strlen(kAnswer), answered_utc_s, answered_ms,
                                   &record, 1, count) == wire::Status::Ok);
    REQUIRE(count == 1);
    const model::AircraftObservation out = observation_of(
        record, answered_utc_s, answered_ms, kGeoidSeparationM, answered_utc_s + 1, 200);
    CHECK(out.address == 0x4CA123);
    CHECK(int(out.address_mapping_table) == int(adsl::kAddressTableIcao));
    CHECK(out.aircraft_category == code(model::AircraftCategory::HeavyFixedWing));
    CHECK(out.flight_state == code(flight::FlightState::Airborne));
    CHECK(out.position_valid);
    CHECK(out.altitude_m == 3764);
    CHECK(out.speed_q == 505);
    CHECK(out.track_c9 == 259);
    CHECK(out.climb_e8 == -21);
    CHECK(out.climb_source == model::ClimbSource::Gnss);
    CHECK(out.fix_age_ms == 1100);
}

TEST_CASE("adsbfi observation: the geoid separation is added to a pressure altitude only") {
    adsbfi::Record record;
    record.alt_baro_valid = true;
    record.alt_baro_ft = 1000;
    CHECK(adsbfi_at_answer(record).altitude_valid);
    CHECK(adsbfi_at_answer(record).altitude_m == 305 + kGeoidSeparationM);
    CHECK(adsbfi_at_answer(record).pressure_altitude_ft == 1000);
    record.alt_geom_valid = true;
    record.alt_geom_ft = 2000;
    CHECK(adsbfi_at_answer(record).altitude_m == 610);
    CHECK_FALSE(adsbfi_at_answer(adsbfi::Record{}).altitude_valid);
}

TEST_CASE("adsbfi observation: a position nobody dated is no position") {
    adsbfi::Record record;
    record.position_valid = true;
    CHECK_FALSE(adsbfi_at_answer(record).position_valid);
    record.seen_pos_valid = true;
    CHECK(adsbfi_at_answer(record).position_valid);
}

TEST_CASE("adsbfi observation: an address that is not ICAO's is not sent as one") {
    adsbfi::Record record;
    record.non_icao = true;
    CHECK(int(adsbfi_at_answer(record).address_mapping_table) == int(adsl::kAddressTableRandom));
}

TEST_CASE("adsbfi observation: the ground, the air and neither are told apart") {
    adsbfi::Record record;
    CHECK(adsbfi_at_answer(record).flight_state == code(flight::FlightState::Unknown));
    record.on_ground = true;
    CHECK(adsbfi_at_answer(record).flight_state == code(flight::FlightState::Ground));
    record.on_ground = false;
    record.alt_baro_valid = true;
    CHECK(adsbfi_at_answer(record).flight_state == code(flight::FlightState::Airborne));
}
