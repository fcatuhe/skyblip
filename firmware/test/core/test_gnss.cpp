#include <cstdlib>
#include <cstring>
#include <string>

#include "core/gnss/nmea.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "test/support/nmea_checksum.h"

using namespace skyblip::gnss;
using skyblip::checksummed;

namespace {
constexpr const char* kNextBurstGga =
    "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";

bool parse(NmeaParser& parser, const std::string& line) {
    return parser.parse_line(line.c_str(), static_cast<int>(line.size()));
}
}

TEST_CASE("gnss: checksum validation") {
    const char* good = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A";
    CHECK(nmea_checksum_ok(good, static_cast<int>(strlen(good))));
    const char* bad = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*00";
    CHECK_FALSE(nmea_checksum_ok(bad, static_cast<int>(strlen(bad))));
}

TEST_CASE("gnss: a DDMM.mmmm coordinate parses to 1e-7 degrees") {
    int32_t latitude = 0;
    REQUIRE(nmea_parse_coordinate("4807.038", 'N', latitude));
    CHECK(std::abs(latitude - 481173000) < 20000);
    int32_t longitude = 0;
    REQUIRE(nmea_parse_coordinate("01131.000", 'W', longitude));
    CHECK(longitude < 0);
    CHECK(std::abs(longitude + 115166667) < 30000);
}

TEST_CASE("gnss: RMC updates fix position, time, speed, track" * doctest::test_suite("main")) {
    NmeaParser parser;
    const char* rmc = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230825,003.1,W*6B";
    CHECK(parser.parse_line(rmc, static_cast<int>(strlen(rmc))));
    CHECK(parser.last_sentence() == Sentence::Rmc);
    const GnssSolution& solution = parser.solution();
    CHECK(solution.fix_valid);
    CHECK(solution.utc_valid);
    CHECK(solution.latitude_1e7 > 480000000);
    CHECK(solution.longitude_1e7 > 0);
    CHECK(solution.speed_valid);
    CHECK(solution.speed_mm_s == 11524);
    CHECK(solution.track_valid);
    CHECK(solution.track_cdeg == 8440);
    CHECK(solution.utc_s == 1755952519u);
}

TEST_CASE("gnss: an RMC that claims a fix with no position is not a fix, whatever came before") {
    NmeaParser parser;
    REQUIRE(
        parse(parser, checksummed("GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230825,,")));
    REQUIRE(parser.solution().fix_valid);

    REQUIRE(parse(parser, checksummed("GPRMC,123520,A,,,,,022.4,084.4,230825,,")));
    CHECK_FALSE(parser.solution().fix_valid);

    REQUIRE(parse(parser, checksummed("GPRMC,123521,A,4807.038,N,,,022.4,084.4,230825,,")));
    CHECK_FALSE(parser.solution().fix_valid);
}

TEST_CASE("gnss: a latitude past 90, a longitude past 180 or a 60th minute is not a fix") {
    for (const char* body : {"GPRMC,123519,A,9000.001,N,01131.000,E,022.4,084.4,230825,,",
                             "GPRMC,123519,A,4807.038,N,18000.001,W,022.4,084.4,230825,,",
                             "GPRMC,123519,A,4860.000,N,01131.000,E,022.4,084.4,230825,,",
                             "GPRMC,123519,A,99999999999.000,N,01131.000,E,022.4,084.4,230825,,",
                             "GPRMC,123519,A,4807.038,,01131.000,E,022.4,084.4,230825,,"}) {
        CAPTURE(body);
        NmeaParser parser;
        REQUIRE(parse(parser, checksummed(body)));
        CHECK_FALSE(parser.solution().fix_valid);
    }

    NmeaParser parser;
    REQUIRE(
        parse(parser, checksummed("GPRMC,123519,A,9000.000,S,18000.000,W,022.4,084.4,230825,,")));
    CHECK(parser.solution().fix_valid);
    CHECK(parser.solution().latitude_1e7 == -900000000);
    CHECK(parser.solution().longitude_1e7 == -1800000000);
}

TEST_CASE("gnss: an altitude no civil receiver reports is refused, never overflowed") {
    NmeaParser parser;
    for (const char* altitude : {"100000.1", "-1000.1", "99999999999999999999.9"}) {
        CAPTURE(altitude);
        const std::string body =
            std::string("GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,") + altitude + ",M,46.9,M,,";
        REQUIRE(parse(parser, checksummed(body.c_str())));
        CHECK_FALSE(parser.solution().altitude_msl_valid);
    }
}

TEST_CASE("gnss: a date past January 2038 is still the right UTC second") {
    NmeaParser parser;
    REQUIRE(
        parse(parser, checksummed("GPRMC,000000,A,4807.038,N,01131.000,E,022.4,084.4,010140,,")));
    CHECK(parser.solution().utc_valid);
    CHECK(parser.solution().utc_s == 2208988800u);
}

TEST_CASE("gnss: the MTK year-1980 date is refused, and so is anything before 2000") {
    NmeaParser parser;
    const char* lie = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230380,003.1,W*6F";
    REQUIRE(parser.parse_line(lie, static_cast<int>(strlen(lie))));
    CHECK(parser.solution().fix_valid);
    CHECK_FALSE(parser.solution().utc_valid);
    CHECK(parser.solution().utc_s == 0);

    CHECK(kTwoDigitYearCeiling == 70);

    const char* zeroes = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,000000,003.1,W*65";
    REQUIRE(parser.parse_line(zeroes, static_cast<int>(strlen(zeroes))));
    CHECK_FALSE(parser.solution().utc_valid);

    const char* good = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230825,003.1,W*6B";
    REQUIRE(parser.parse_line(good, static_cast<int>(strlen(good))));
    CHECK(parser.solution().utc_valid);
}

TEST_CASE("gnss: a date that is not six digits carries no UTC") {
    NmeaParser parser;
    const char* rmc = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,0101/0,003.1,W*7A";
    REQUIRE(parser.parse_line(rmc, static_cast<int>(strlen(rmc))));
    CHECK_FALSE(parser.solution().utc_valid);
}

TEST_CASE("gnss: RMC time is UTC already, so no leap-second offset is applied") {
    NmeaParser parser;
    const char* rmc = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230825,003.1,W*6B";
    REQUIRE(parser.parse_line(rmc, static_cast<int>(strlen(rmc))));
    CHECK(parser.solution().utc_s == 1755952519u);
    CHECK(parser.solution().utc_s != 1755952519u + 18u);
}

TEST_CASE("gnss: GGA updates altitude and sats") {
    NmeaParser parser;
    const char* gga = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";
    CHECK(parser.parse_line(gga, static_cast<int>(strlen(gga))));
    const GnssSolution& solution = parser.solution();
    CHECK(solution.altitude_msl_mm == 545400);
    CHECK(int(solution.satellites) == 8);
    CHECK(int(solution.fix_quality) == 1);
}

TEST_CASE("gnss: GGA carries MSL and ellipsoidal height as separate values" *
          doctest::test_suite("main")) {
    NmeaParser parser;
    const char* gga = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";
    REQUIRE(parser.parse_line(gga, static_cast<int>(strlen(gga))));
    const GnssSolution& solution = parser.solution();
    CHECK(solution.altitude_msl_valid);
    CHECK(solution.altitude_msl_mm == 545400);
    CHECK(solution.geoid_separation_mm == 46900);
    CHECK(solution.geoid_measured);
    CHECK(solution.altitude_hae_valid);
    CHECK(solution.altitude_hae_mm == 592300);
}

TEST_CASE("gnss: a receiver that omits the geoid separation falls back and says so") {
    NmeaParser parser;
    const char* omitted = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,,M,,*52";
    REQUIRE(parser.parse_line(omitted, static_cast<int>(strlen(omitted))));
    CHECK_FALSE(parser.solution().geoid_measured);
    CHECK(parser.solution().geoid_separation_mm == kDefaultGeoidSeparationMm);
    CHECK(parser.solution().altitude_msl_mm == 545400);
    CHECK(parser.solution().altitude_hae_mm == 545400 + kDefaultGeoidSeparationMm);
}

TEST_CASE("gnss: a 0.0 geoid separation is measured, so field 9 is the ellipsoidal height") {
    NmeaParser parser;
    const char* zero = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,0.0,M,,*7C";
    REQUIRE(parser.parse_line(zero, static_cast<int>(strlen(zero))));
    CHECK(parser.solution().geoid_measured);
    CHECK(parser.solution().geoid_separation_mm == 0);
    CHECK(parser.solution().altitude_hae_mm == 545400);
}

TEST_CASE("gnss: GGA carries HDOP in hundredths") {
    NmeaParser parser;
    const char* sharp = "$GPGGA,101530,4736.2417,N,00834.9028,E,1,09,1.25,612.3,M,47.4,M,,*70";
    REQUIRE(parser.parse_line(sharp, static_cast<int>(strlen(sharp))));
    CHECK(parser.solution().hdop_e2 == 125);

    const char* poor = "$GPGGA,101530,4736.2417,N,00834.9028,E,1,09,4.80,612.3,M,47.4,M,,*7A";
    REQUIRE(parser.parse_line(poor, static_cast<int>(strlen(poor))));
    CHECK(parser.solution().hdop_e2 == 480);
}

TEST_CASE("gnss: GSA carries VDOP in hundredths") {
    NmeaParser parser;
    const char* gsa = "$GPGSA,A,3,04,05,,09,12,,,24,,,,,2.50,1.25,2.10*0D";
    REQUIRE(parser.parse_line(gsa, static_cast<int>(strlen(gsa))));
    CHECK(parser.last_sentence() == Sentence::Gsa);
    CHECK(parser.solution().vdop_e2 == 210);

    REQUIRE(parser.parse_line(kNextBurstGga, static_cast<int>(strlen(kNextBurstGga))));
    const char* flat = "$GPGSA,A,2,04,05,,09,12,,,24,,,,,2.50,1.25,*11";
    REQUIRE(parser.parse_line(flat, static_cast<int>(strlen(flat))));
    CHECK(parser.solution().vdop_e2 == 0);
}

TEST_CASE("gnss: GSA says whether the receiver solved for height") {
    NmeaParser parser;
    const char* solid = "$GPGSA,A,3,04,05,,09,12,,,24,,,,,2.50,1.25,2.10*0D";
    REQUIRE(parser.parse_line(solid, static_cast<int>(strlen(solid))));
    CHECK(parser.solution().fix_mode == kFixMode3D);

    REQUIRE(parser.parse_line(kNextBurstGga, static_cast<int>(strlen(kNextBurstGga))));
    const char* flat = "$GPGSA,A,2,04,05,,09,12,,,24,,,,,2.50,1.25,*11";
    REQUIRE(parser.parse_line(flat, static_cast<int>(strlen(flat))));
    CHECK(parser.solution().fix_mode == kFixMode2D);
}

TEST_CASE("gnss: a GSA that says 2D carries no VDOP, even one it prints") {
    NmeaParser parser;
    const char* flat = "$GPGSA,A,2,04,05,,09,12,,,24,,,,,2.50,1.25,3.10*0D";
    REQUIRE(parser.parse_line(flat, static_cast<int>(strlen(flat))));
    CHECK(parser.solution().fix_mode == kFixMode2D);
    CHECK(parser.solution().vdop_e2 == 0);
}

TEST_CASE("gnss: a GSA with no DOP still says the receiver lost its height") {
    NmeaParser parser;
    const char* solid = "$GNGSA,A,3,04,05,,09,12,,,24,,,,,2.50,1.25,2.10,1*0E";
    REQUIRE(parser.parse_line(solid, static_cast<int>(strlen(solid))));
    REQUIRE(parser.solution().vdop_e2 == 210);

    REQUIRE(parser.parse_line(kNextBurstGga, static_cast<int>(strlen(kNextBurstGga))));
    const char* flat = "$GNGSA,A,2,04,05,,09,12,,,24,,,,,,,,1*13";
    REQUIRE(parser.parse_line(flat, static_cast<int>(strlen(flat))));
    CHECK(parser.solution().fix_mode == kFixMode2D);
    CHECK(parser.solution().vdop_e2 == 0);

    REQUIRE(parser.parse_line(kNextBurstGga, static_cast<int>(strlen(kNextBurstGga))));
    const char* lost = "$GNGSA,A,1,,,,,,,,,,,,,,,,1*1D";
    REQUIRE(parser.parse_line(lost, static_cast<int>(strlen(lost))));
    CHECK(parser.solution().fix_mode == 1);
    CHECK(parser.solution().vdop_e2 == 0);
}

TEST_CASE("gnss: a GSA with no DOP beside a solving one is a constellation that solved nothing") {
    NmeaParser parser;
    const char* solved = "$GNGSA,A,3,04,05,,09,12,,,24,,,,,2.50,1.25,2.10,1*0E";
    REQUIRE(parser.parse_line(solved, static_cast<int>(strlen(solved))));
    REQUIRE(parser.solution().fix_mode == kFixMode3D);
    REQUIRE(parser.solution().vdop_e2 == 210);

    const char* idle = "$GNGSA,A,1,,,,,,,,,,,,,,,,2*1E";
    REQUIRE(parser.parse_line(idle, static_cast<int>(strlen(idle))));
    CHECK(parser.solution().fix_mode == kFixMode3D);
    CHECK(parser.solution().vdop_e2 == 210);
}

TEST_CASE("gnss: sentences we switched off are counted, not silently dropped") {
    NmeaParser parser;
    const char* gll = "$GPGLL,4736.2417,N,00834.9028,E,101530,A,A*4B";
    const char* vtg = "$GPVTG,084.4,T,,M,022.4,N,041.5,K,A*01";
    const char* gga = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";

    CHECK_FALSE(parser.parse_line(gll, static_cast<int>(strlen(gll))));
    CHECK_FALSE(parser.parse_line(vtg, static_cast<int>(strlen(vtg))));
    CHECK(parser.unrequested() == 2);

    REQUIRE(parser.parse_line(gga, static_cast<int>(strlen(gga))));
    CHECK(parser.unrequested() == 2);

    const char* other = "$GPZDA,101530.00,13,09,2026,00,00*6D";
    CHECK_FALSE(parser.parse_line(other, static_cast<int>(strlen(other))));
    CHECK(parser.unrequested() == 2);
}

TEST_CASE("gnss: a GGA without a solution reports no altitude") {
    NmeaParser parser;
    const char* none = "$GPGGA,101530,4736.2417,N,00834.9028,E,0,00,99.99,,M,,M,,*7F";
    REQUIRE(parser.parse_line(none, static_cast<int>(strlen(none))));
    CHECK_FALSE(parser.solution().altitude_msl_valid);
    CHECK_FALSE(parser.solution().altitude_hae_valid);
    CHECK(int(parser.solution().fix_quality) == 0);
}

TEST_CASE("gnss: byte-wise feed reconstructs a sentence") {
    NmeaParser parser;
    const char* gga = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n";
    bool got = false;
    for (const char* character = gga; *character; character++) got |= parser.feed(*character);
    CHECK(got);
    CHECK(parser.solution().altitude_msl_mm == 545400);
    CHECK(parser.solution().altitude_hae_mm == 592300);
}

TEST_CASE("gnss: a fix is timestamped before its sentence arrived") {
    GnssSolution solution{};
    solution.pps_latency_ms = 135;
    CHECK(solution_instant_ms(solution, 10'000) == 9'865);

    GnssSolution bare{};
    CHECK(solution_instant_ms(bare, 10'000) == 10'000);

    CHECK(static_cast<uint32_t>(500 - solution_instant_ms(solution, 100)) == 535);
}

TEST_CASE("gnss: a locked PPS edge dates the fix, not the stamped latency" *
          doctest::test_suite("main")) {
    GnssSolution solution{};
    solution.pps_latency_ms = 333;

    CHECK(solution_instant_ms(solution, 10'333, 10'000, true) == 10'000);

    CHECK(solution_instant_ms(solution, 10'333, 10'000, false) == 10'000);
    CHECK(solution_instant_ms(solution, 11'400, 10'000, true) == 11'000);
}

TEST_CASE("gnss: a truncated GGA is refused, checksum or no checksum") {
    NmeaParser parser;
    const char* whole = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";
    REQUIRE(parser.parse_line(whole, static_cast<int>(strlen(whole))));
    REQUIRE(parser.solution().altitude_msl_mm == 545400);

    const char* cut = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9*7C";
    REQUIRE(nmea_checksum_ok(cut, static_cast<int>(strlen(cut))));
    CHECK_FALSE(parser.parse_line(cut, static_cast<int>(strlen(cut))));

    const char* empty = "$GPGGA,,,,,,,,,,,,,,*56";
    REQUIRE(nmea_checksum_ok(empty, static_cast<int>(strlen(empty))));
    CHECK(static_cast<int>(strlen(empty)) < kGgaLengthFloorBytes);
    CHECK_FALSE(parser.parse_line(empty, static_cast<int>(strlen(empty))));

    CHECK(parser.solution().altitude_msl_mm == 545400);
    CHECK(parser.solution().sentences == 1);
}

TEST_CASE("gnss: the receiver names itself in a $GPTXT, and the version is kept") {
    NmeaParser parser;
    CHECK_FALSE(parser.identified());
    CHECK(parser.firmware_version()[0] == 0);

    const char* banner = "$GPTXT,01,01,02,SW=URANUS5,V5.1.0.0*1F";
    CHECK(parser.parse_line(banner, static_cast<int>(strlen(banner))));
    CHECK(parser.last_sentence() == Sentence::Txt);
    CHECK(parser.identified());
    CHECK(strcmp(parser.firmware_version(), "URANUS5,V5.1.0.0") == 0);

    CHECK(parser.solution().sentences == 0);

    const char* antenna = "$GPTXT,01,01,01,ANTSTATUS=OK*38";
    CHECK_FALSE(parser.parse_line(antenna, static_cast<int>(strlen(antenna))));
    CHECK(strcmp(parser.firmware_version(), "URANUS5,V5.1.0.0") == 0);
}

TEST_CASE("gnss: a banner keeps its printable ASCII only, whatever bytes the checksum covered") {
    NmeaParser parser;
    CHECK(parse(parser, checksummed("GPTXT,01,01,02,SW=URAN\xC3US5,V5.1\x01.0\xFF.0\x7F")));
    CHECK(strcmp(parser.firmware_version(), "URANUS5,V5.1.0.0") == 0);

    CHECK_FALSE(parse(parser, checksummed("GPTXT,01,01,02,SW=\xC3\xA9")));
    CHECK(strcmp(parser.firmware_version(), "URANUS5,V5.1.0.0") == 0);
}

TEST_CASE("gnss: corrupt checksum is rejected, no update") {
    NmeaParser parser;
    const char* bad = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*00";
    CHECK_FALSE(parser.parse_line(bad, static_cast<int>(strlen(bad))));
    CHECK(parser.solution().sentences == 0);
}

TEST_CASE("gnss: a solution is kept at the precision the receiver reported, not the wire's") {
    NmeaParser parser;
    const char* rmc = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.47,084.43,230825,,,A*79";
    REQUIRE(parser.parse_line(rmc, static_cast<int>(strlen(rmc))));
    const GnssSolution& solution = parser.solution();

    CHECK(solution.speed_mm_s == 11560);
    CHECK(solution.track_cdeg == 8443);

    CHECK(skyblip::to_speed_q(skyblip::MillimetresPerSecond(solution.speed_mm_s)).value == 46);
    CHECK(skyblip::to_cordic9(skyblip::CentiDegrees(solution.track_cdeg)).value == 120);
}
