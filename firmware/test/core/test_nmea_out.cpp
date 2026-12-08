#include <cstdlib>
#include <cstring>
#include <string>

#include "core/comms/config.h"
#include "core/flight/extrapolate.h"
#include "core/flight/state.h"
#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/protocol/adsl.h"
#include "core/protocol/callsign.h"
#include "core/protocol/nmea_out.h"
#include "core/traffic/range.h"
#include "doctest/doctest.h"
#include "ports/link.h"
#include "test/support/nmea_checksum.h"
#include "test/support/nmea_traffic.h"
#include "test/support/timed_fix.h"

using namespace skyblip;
using namespace skyblip::protocol;

TEST_CASE("nmea: checksum appended correctly") {
    char buffer[128];
    int written = format_pgrmz(buffer, sizeof(buffer), 3500);
    std::string sentence(buffer, written);
    CHECK(sentence.rfind("$PGRMZ,", 0) == 0);
    CHECK(checksum_ok(sentence));
    CHECK(sentence.substr(sentence.size() - 2) == "\r\n");
}

// Garmin's field 3 reads 2 for a user altitude and 3 for a GPS altitude, and FLARM only sends 2.
TEST_CASE("nmea: PGRMZ marks its altitude barometric, as FLARM does, with a fix or without") {
    char buffer[128];
    int written = format_pgrmz(buffer, sizeof(buffer), 3500);
    CHECK(std::string(buffer, written) == "$PGRMZ,3500,F,2*0C\r\n");

    written = format_pgrmz(buffer, sizeof(buffer), -646);
    CHECK(std::string(buffer, written).rfind("$PGRMZ,-646,F,2*", 0) == 0);
}

TEST_CASE("nmea: GPGSA tells a 3D fix, a 2D fix and no fix apart, with their DOPs") {
    auto own = own_at(481000000, 81000000, 1000);
    own.hdop_e2 = 90;
    own.vdop_e2 = 120;
    char buffer[128];
    int written = format_gpgsa(buffer, sizeof(buffer), own);
    CHECK(std::string(buffer, written) == "$GPGSA,A,3,,,,,,,,,,,,,1.50,0.90,1.20*0C\r\n");

    own.vdop_e2 = 0;
    own.altitude_hae_valid = false;
    written = format_gpgsa(buffer, sizeof(buffer), own);
    CHECK(std::string(buffer, written) == "$GPGSA,A,2,,,,,,,,,,,,,,0.90,*0A\r\n");

    own.fix_valid = false;
    written = format_gpgsa(buffer, sizeof(buffer), own);
    CHECK(std::string(buffer, written) == "$GPGSA,A,1,,,,,,,,,,,,,,,*1E\r\n");
}

TEST_CASE("nmea: PFLAA rounds a sinking target's climb to the nearest tenth, as a climbing one's") {
    const auto own = own_at(481000000, 81000000, 1000);
    auto target = heard(model::Source::AdslDirect, 481100000, 81100000, 1500);
    char buffer[128];
    for (const auto& [climb_e8, sent] : {std::pair<int16_t, const char*>{-40, ",-5.0,"},
                                         {-3, ",-0.4,"},
                                         {3, ",0.4,"},
                                         {-1, ",-0.1,"},
                                         {40, ",5.0,"}}) {
        CAPTURE(climb_e8);
        target.climb_e8 = climb_e8;
        const int written = format_pflaa(buffer, sizeof(buffer), own, target, 0, nullptr);
        CHECK(std::string(buffer, written).find(sent) != std::string::npos);
    }
}

TEST_CASE("nmea: relative geometry, target due north is +north, ~0 east") {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.latitude_1e7 = own.latitude_1e7 + 10000000;
    observation.longitude_1e7 = own.longitude_1e7;
    observation.altitude_m = 1200;
    int32_t north_m, east_m, up_m;
    bool up_valid;
    REQUIRE(flight::relative_north_east_up(own, observation, north_m, east_m, up_m, up_valid));
    CHECK(north_m > 100000);
    CHECK(std::abs(east_m) < 100);
    CHECK(up_m == 200);
}

TEST_CASE("nmea: a target across the antimeridian is metres away, not the width of the earth") {
    auto own = own_at(0, 1799999000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.latitude_1e7 = own.latitude_1e7;
    observation.longitude_1e7 = -1799999000;
    observation.altitude_m = 1000;
    int32_t north_m, east_m, up_m;
    bool up_valid;
    REQUIRE(flight::relative_north_east_up(own, observation, north_m, east_m, up_m, up_valid));
    CHECK(north_m == 0);
    CHECK(east_m == doctest::Approx(22).epsilon(0.05));
}

TEST_CASE("nmea: PFLAA carries the id, the relative position and the checksum" *
          doctest::test_suite("main")) {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.address = 0xC5D804;
    observation.address_mapping_table = 6;
    observation.aircraft_category = 4;
    observation.speed_valid = true;
    observation.speed_q = 120;
    observation.climb_valid = true;
    observation.climb_e8 = 16;
    observation.track_c9 = 128;
    observation.latitude_1e7 = own.latitude_1e7 + 100000;
    observation.longitude_1e7 = own.longitude_1e7 + 100000;
    observation.altitude_m = 1150;
    char buffer[128];
    int written = format_pflaa(buffer, sizeof(buffer), own, observation, 2, nullptr);
    REQUIRE(written > 0);
    std::string sentence(buffer, written);
    CHECK(sentence.rfind("$PFLAA,2,", 0) == 0);
    CHECK(sentence.find(",2,C5D804,") != std::string::npos);
    CHECK(checksum_ok(sentence));
}

TEST_CASE("nmea: PFLAA carries a known callsign behind the address, as OGN's does" *
          doctest::test_suite("main")) {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.address = 0xC5D804;
    observation.address_mapping_table = 0x06;
    observation.latitude_1e7 = own.latitude_1e7 + 100000;
    observation.longitude_1e7 = own.longitude_1e7;
    observation.altitude_m = 1000;

    char buffer[128];
    int written = format_pflaa(buffer, sizeof(buffer), own, observation, 0, "D-KXYZ");
    REQUIRE(written > 0);
    std::string named(buffer, written);
    CHECK(named.find(",2,C5D804!D-KXYZ,") != std::string::npos);
    CHECK(checksum_ok(named));

    written = format_pflaa(buffer, sizeof(buffer), own, observation, 0, "");
    REQUIRE(written > 0);
    std::string unnamed(buffer, written);
    CHECK(unnamed.find(",2,C5D804,") != std::string::npos);
    CHECK(checksum_ok(unnamed));
}

TEST_CASE("nmea: PFLAA keeps its eleven fields whatever callsign a receiver accepts") {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.address = 0xC5D804;
    observation.address_mapping_table = 0x06;
    observation.latitude_1e7 = own.latitude_1e7 + 100000;
    observation.longitude_1e7 = own.longitude_1e7;
    observation.altitude_m = 1000;

    for (int character = 1; character < 256; character++) {
        adsl::Packet packet{};
        from_own_callsign(packet, 0x123456, 58, "D-KXYZ");
        adsl_edge::information_text(packet)[1] = static_cast<char>(character);
        char name[adsl_edge::kInformationTextBytes + 1] = {0};
        if (callsign_of(packet, name, sizeof(name)) == 0) continue;

        CAPTURE(character);
        char buffer[128];
        const int written = format_pflaa(buffer, sizeof(buffer), own, observation, 0, name);
        REQUIRE(written > 0);
        const std::string sentence(buffer, written);
        CHECK(data_fields(sentence) == 11);
        CHECK(sentence.find('$', 1) == std::string::npos);
        CHECK(sentence.find('*') == sentence.rfind('*'));
        CHECK(checksum_ok(sentence));
    }
}

TEST_CASE(
    "nmea: PFLAA marks an ADS-B target with NoTrack 0, Source 1 and the level that placed it") {
    const auto own = own_at(481000000, 81000000, 1000);
    auto target = heard(model::Source::Adsb, 481100000, 81100000, 1500);
    target.rssi_dbm = -87;
    char buffer[128];
    const int written = format_pflaa(buffer, sizeof(buffer), own, target, 0, "DLH4AB");
    const std::string sentence(buffer, written);
    CHECK(sentence == "$PFLAA,0,1113,743,500,1,3C6586!DLH4AB,90,,62,5.0,9,0,1,-87*4B\r\n");
    CHECK(data_fields(sentence) == 14);
    CHECK(checksum_ok(sentence));
}

TEST_CASE("nmea: PFLAA leaves RSSI empty for an ADS-B target placed by a frame with no level") {
    const auto own = own_at(481000000, 81000000, 1000);
    auto target = heard(model::Source::Adsb, 481100000, 81100000, 1500);
    target.rssi_dbm = -87;
    target.rssi_valid = false;
    char buffer[128];
    const int written = format_pflaa(buffer, sizeof(buffer), own, target, 0, "DLH4AB");
    CHECK(std::string(buffer, written) ==
          "$PFLAA,0,1113,743,500,1,3C6586!DLH4AB,90,,62,5.0,9,0,1,*69\r\n");
}

TEST_CASE("nmea: PFLAA for an ADS-L target is the eleven fields it always was") {
    const auto own = own_at(481000000, 81000000, 1000);
    const auto target = heard(model::Source::AdslDirect, 481100000, 81100000, 1500);
    char buffer[128];
    const int written = format_pflaa(buffer, sizeof(buffer), own, target, 0, "D-KXYZ");
    const std::string sentence(buffer, written);
    CHECK(sentence == "$PFLAA,0,1113,743,500,2,DD8F12!D-KXYZ,90,,62,5.0,1*41\r\n");
    CHECK(data_fields(sentence) == 11);
    CHECK(checksum_ok(sentence));

    for (const auto source : {model::Source::AdslUplink, model::Source::Alptas}) {
        auto other = target;
        other.source = source;
        const int other_written = format_pflaa(buffer, sizeof(buffer), own, other, 0, "D-KXYZ");
        CHECK(std::string(buffer, other_written) == sentence);
    }
}

TEST_CASE("nmea: PFLAA gives a transponder with no position as FLARM's non-directional target" *
          doctest::test_suite("main")) {
    char buffer[128];
    const int written =
        format_pflaa_non_directional(buffer, sizeof(buffer), 0x3A0001, 152, nullptr);
    const std::string sentence(buffer, written);
    CHECK(sentence == "$PFLAA,0,7408,,152,1,3A0001,,,,,0,0,6,*23\r\n");
    CHECK(data_fields(sentence) == 14);
    CHECK(checksum_ok(sentence));

    const int named =
        format_pflaa_non_directional(buffer, sizeof(buffer), 0x3A0001, -610, "D-EFGH");
    CHECK(std::string(buffer, named) == "$PFLAA,0,7408,,-610,1,3A0001!D-EFGH,,,,,0,0,6,*4B\r\n");
}

TEST_CASE("nmea: a non-directional PFLAA keeps the widest callsign whole inside 82 characters") {
    char buffer[128];
    const int written =
        format_pflaa_non_directional(buffer, sizeof(buffer), 0xFFFFFF, INT32_MIN, "ABCDEFGHIJKLMN");
    const std::string sentence(buffer, written);
    CHECK(sentence.find(",1,FFFFFF!ABCDEFGHIJKLMN,") != std::string::npos);
    CHECK(written <= kNmeaSentenceCeilingBytes);
    CHECK(data_fields(sentence) == 14);
}

TEST_CASE("nmea: PFLAA returns 0 without own position") {
    model::Ownship own{};
    model::AircraftObservation observation{};
    observation.position_valid = true;
    char buffer[128];
    CHECK(format_pflaa(buffer, sizeof(buffer), own, observation, 0, nullptr) == 0);
}

TEST_CASE("nmea: a target that sends no altitude gets no PFLAA") {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.latitude_1e7 = own.latitude_1e7 + 10000;
    observation.longitude_1e7 = own.longitude_1e7;
    observation.altitude_m = 1000;
    char buffer[128];
    CHECK(format_pflaa(buffer, sizeof(buffer), own, observation, 1, nullptr) > 0);

    observation.altitude_valid = false;
    CHECK(format_pflaa(buffer, sizeof(buffer), own, observation, 1, nullptr) == 0);
}

TEST_CASE("nmea: PFLAU leaves RelativeVertical empty for a threat with no altitude") {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation threat{};
    threat.address = 0x112233;
    char buffer[128];
    const int written =
        format_pflau(buffer, sizeof(buffer), own, true, 1, &threat, 1, 45, 0, false, 800);
    const std::string sentence(buffer, written);
    CHECK(sentence.rfind("$PFLAU,1,1,2,1,1,45,2,,800,112233*", 0) == 0);
    CHECK(data_fields(sentence) == 10);
    CHECK(checksum_ok(sentence));
}

TEST_CASE("nmea: PFLAU reports the receive count, the GPS state and the threat" *
          doctest::test_suite("main")) {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation threat{};
    threat.address = 0x112233;
    char buffer[128];
    int written =
        format_pflau(buffer, sizeof(buffer), own, true, 5, &threat, 3, 45, -50, true, 800);
    std::string sentence(buffer, written);
    CHECK(sentence.rfind("$PFLAU,5,1,2,1,3,", 0) == 0);
    CHECK(sentence.find("112233") != std::string::npos);
    const int back =
        format_pflau(buffer, sizeof(buffer), own, true, 5, &threat, 3, -45, -50, true, 800);
    CHECK(std::string(buffer, back).find(",-45,") != std::string::npos);
    CHECK(checksum_ok(sentence));
}

TEST_CASE("nmea: PFLAU's GPS field is the flight state, as FLARM defines it") {
    auto own = own_at(481000000, 81000000, 1000);
    own.flight_state = static_cast<uint8_t>(flight::FlightState::Ground);
    CHECK(pflau_gps(own) == 1);

    own.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    CHECK(pflau_gps(own) == 2);

    own.flight_state = static_cast<uint8_t>(flight::FlightState::Unknown);
    CHECK(pflau_gps(own) == 2);

    own.fix_valid = false;
    CHECK(pflau_gps(own) == 0);
}

TEST_CASE("nmea: PFLAU GPS 1 on the ground reads as a 2D fix on XCSoar, and is still sent") {
    auto own = own_at(481000000, 81000000, 1000);
    own.flight_state = static_cast<uint8_t>(flight::FlightState::Ground);
    char buffer[128];
    const int written =
        format_pflau(buffer, sizeof(buffer), own, true, 0, nullptr, 0, 0, 0, false, 0);
    CHECK(std::string(buffer, written).rfind("$PFLAU,0,1,1,1,0,", 0) == 0);

    own.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    const int air = format_pflau(buffer, sizeof(buffer), own, true, 0, nullptr, 0, 0, 0, false, 0);
    CHECK(std::string(buffer, air).rfind("$PFLAU,0,1,2,1,0,", 0) == 0);
}

TEST_CASE("nmea: PFLAU carries all ten fields, empty sky or not") {
    auto own = own_at(481000000, 81000000, 1000);
    own.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    char buffer[128];

    const int quiet =
        format_pflau(buffer, sizeof(buffer), own, true, 0, nullptr, 0, 0, 0, false, 0);
    const std::string nothing_out_there(buffer, quiet);
    CHECK(nothing_out_there.rfind("$PFLAU,0,1,2,1,0,,0,,,*4C", 0) == 0);
    CHECK(data_fields(nothing_out_there) == 10);
    CHECK(checksum_ok(nothing_out_there));

    model::AircraftObservation threat{};
    threat.address = 0x112233;
    const int seen =
        format_pflau(buffer, sizeof(buffer), own, true, 1, &threat, 2, -45, -50, true, 800);
    const std::string with_a_threat(buffer, seen);
    CHECK(data_fields(with_a_threat) == 10);
    CHECK(checksum_ok(with_a_threat));
}

TEST_CASE("nmea: PFLAU's TX field follows the transmitter's own gate, not the clock's validity") {
    auto own = own_at(481000000, 81000000, 1000);
    char buffer[128];
    const int silent =
        format_pflau(buffer, sizeof(buffer), own, false, 2, nullptr, 0, 0, 0, false, 0);
    CHECK(std::string(buffer, silent).rfind("$PFLAU,2,0,2,1,0,", 0) == 0);

    const int sending =
        format_pflau(buffer, sizeof(buffer), own, true, 2, nullptr, 0, 0, 0, false, 0);
    CHECK(std::string(buffer, sending).rfind("$PFLAU,2,1,2,1,0,", 0) == 0);
}

TEST_CASE("nmea: every ADS-L category reaches PFLAA as the FLARM aircraft type it names" *
          doctest::test_suite("main")) {
    const uint8_t expected[18] = {0x0, 0x8, 0x9, 0x3, 0x1, 0xB, 0x8, 0x7, 0x4,
                                  0x3, 0x3, 0xD, 0xD, 0xD, 0xD, 0x3, 0x6, 0x7};
    for (uint8_t category = 0; category < 18; category++) {
        CAPTURE(int(category));
        CHECK(int(adsl_category_to_alptas_type(category)) == int(expected[category]));
    }
}

TEST_CASE("nmea: an ADS-L category past G.1.3's table reaches PFLAA as no type") {
    CHECK(adsl_category_to_alptas_type(18) == 0x0);
    CHECK(adsl_category_to_alptas_type(31) == 0x0);
    CHECK(adsl_category_to_alptas_type(0xFF) == 0x0);
}

TEST_CASE(
    "nmea: address_mapping_table_to_id_type never answers 0 - SkyDemon draws nothing for it") {
    CHECK(address_mapping_table_to_id_type(5) == 1);
    CHECK(address_mapping_table_to_id_type(6) == 2);
    CHECK(address_mapping_table_to_id_type(7) == 2);
    CHECK(address_mapping_table_to_id_type(0) == 2);
    CHECK(address_mapping_table_to_id_type(4) == 2);
    for (int table = 0; table < 64; table++)
        CHECK(address_mapping_table_to_id_type(static_cast<uint8_t>(table)) != 0);
}

TEST_CASE("nmea: GPRMC/GPGGA carry own-ship's own absolute position" *
          doctest::test_suite("main")) {
    auto own = own_at(481234500, -81234500, 1000);
    own.utc_s = kBaseUtcS + 3661u;
    own.altitude_msl_mm = 950000;
    own.satellites = 8;
    own.hdop_e2 = 120;
    own.speed_mm_s = 40000;
    own.track_cdeg = 9000;

    char buffer[128];
    const int rmc_written = format_gprmc(buffer, sizeof(buffer), own);
    REQUIRE(rmc_written > 0);
    const std::string rmc(buffer, rmc_written);
    CHECK(checksum_ok(rmc));
    CHECK(rmc.substr(rmc.size() - 2) == "\r\n");
    CHECK(rmc == "$GPRMC,010101,A,4807.4070,N,00807.4070,W,77.8,90,020826,,,A*76\r\n");

    const int gga_written = format_gpgga(buffer, sizeof(buffer), own);
    REQUIRE(gga_written > 0);
    const std::string gga(buffer, gga_written);
    CHECK(checksum_ok(gga));
    CHECK(gga == "$GPGGA,010101,4807.4070,N,00807.4070,W,1,08,1.20,950,M,50,M,,*67\r\n");
}

TEST_CASE("nmea: GPRMC/GPGGA emit nothing without a UTC time, fix or not") {
    char buffer[128];
    model::Ownship own = own_at(481000000, 81000000, 1000);

    model::Ownship no_utc = own;
    no_utc.utc_valid = false;
    CHECK(format_gprmc(buffer, sizeof(buffer), no_utc) == 0);
    CHECK(format_gpgga(buffer, sizeof(buffer), no_utc) == 0);
}

TEST_CASE("nmea: the widest sentence these can produce still fits the narrowest payload") {
    model::Ownship own = own_at(-899999999, -1799999999, -999);
    own.utc_valid = true;
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.address = 0xFFFFFF;
    observation.address_mapping_table = 0x06;
    observation.latitude_1e7 = 899999999;
    observation.longitude_1e7 = 1799999999;
    observation.altitude_m = 99999;
    observation.track_c9 = 511;
    observation.speed_q = 65535;
    observation.climb_e8 = 32767;
    observation.speed_valid = true;
    observation.climb_valid = true;
    observation.aircraft_category = 11;
    observation.flight_state = 2;

    char buffer[256];
    const int traffic = format_pflaa(buffer, sizeof(buffer), own, observation, 3, "ABCDEFGHIJKLMN");
    CHECK(traffic > 0);
    CHECK(traffic <= comms::kSmallestSupportedPayloadBytes);
    const int status = format_pflau(buffer, sizeof(buffer), own, true, 99, &observation, 3, -180,
                                    -99999, true, 999999);
    CHECK(status > 0);
    CHECK(status <= comms::kSmallestSupportedPayloadBytes);
    CHECK(traffic > ports::kMinimumLinkPayloadBytes);

    own.speed_mm_s = 16383750;
    own.track_cdeg = 35999;
    own.satellites = 255;
    own.hdop_e2 = 65535;
    own.altitude_msl_mm = -9999000;
    own.utc_s = 4294967295u;
    const int rmc = format_gprmc(buffer, sizeof(buffer), own);
    CHECK(rmc > 0);
    CHECK(rmc <= comms::kSmallestSupportedPayloadBytes);
    const int gga = format_gpgga(buffer, sizeof(buffer), own);
    CHECK(gga > 0);
    CHECK(gga <= comms::kSmallestSupportedPayloadBytes);

    Lk8Ex1 widest{};
    widest.pressure_pa = 4000000000u;
    widest.altitude_m = 2000000;
    widest.vario_cm_s = -2000000;
    widest.temperature_c = -2000;
    widest.battery_percent = 255;
    widest.pressure_valid = widest.altitude_valid = widest.vario_valid = true;
    widest.temperature_valid = widest.battery_valid = true;
    const int lk8ex1_written = format_lk8ex1(buffer, sizeof(buffer), widest);
    CHECK(lk8ex1_written > 0);
    CHECK(lk8ex1_written <= comms::kSmallestSupportedPayloadBytes);
}

TEST_CASE("nmea: PFLAA hides a stealth target's name and climb unless it is the alarm") {
    auto own = own_at(481000000, 81000000, 1000);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.address = 0xC5D804;
    observation.address_mapping_table = 0x06;
    observation.latitude_1e7 = own.latitude_1e7 + 100000;
    observation.longitude_1e7 = own.longitude_1e7;
    observation.altitude_m = 1000;
    observation.climb_valid = true;
    observation.climb_e8 = 40;
    observation.stealth = true;

    char buffer[128];
    int written = format_pflaa(buffer, sizeof(buffer), own, observation, 0, "D-KXYZ");
    REQUIRE(written > 0);
    std::string hidden(buffer, written);
    CHECK(hidden.find("D-KXYZ") == std::string::npos);
    CHECK(hidden.find(",5.0,") == std::string::npos);
    CHECK(checksum_ok(hidden));

    written = format_pflaa(buffer, sizeof(buffer), own, observation, 1, "D-KXYZ");
    REQUIRE(written > 0);
    std::string alarm(buffer, written);
    CHECK(alarm.find("!D-KXYZ") != std::string::npos);
    CHECK(alarm.find(",5.0,") != std::string::npos);
}
