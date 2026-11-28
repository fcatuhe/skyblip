#include <cstdio>
#include <cstring>
#include <string>

#include "core/gnss/nmea.h"
#include "doctest/doctest.h"

using namespace skyblip::gnss;

namespace {
std::string checksummed(const char* body) {
    uint8_t checksum = 0;
    for (const char* character = body; *character; character++)
        checksum ^= static_cast<uint8_t>(*character);
    char tail[4];
    std::snprintf(tail, sizeof(tail), "*%02X", checksum);
    return std::string("$") + body + tail;
}

bool parse(NmeaParser& parser, const std::string& line) {
    return parser.parse_line(line.c_str(), static_cast<int>(line.size()));
}

std::string rmc_on(const char* stamp, const char* date) {
    return checksummed(
        (std::string("GPRMC,") + stamp + ",A,4807.038,N,01131.000,E,022.4,084.4," + date + ",,,A")
            .c_str());
}

std::string rmc_at(const char* stamp) {
    return checksummed(
        (std::string("GPRMC,") + stamp + ",A,4807.038,N,01131.000,E,022.4,084.4,230325,,,A")
            .c_str());
}

std::string gga_at(const char* stamp) {
    return checksummed(
        (std::string("GPGGA,") + stamp + ",4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,")
            .c_str());
}
}

TEST_CASE("gnss: the milliseconds of an RMC stamp are the solution's own") {
    NmeaParser parser;
    REQUIRE(parse(parser, rmc_at("123519.500")));
    CHECK(parser.solution().utc_ms == 500);
    CHECK(parser.solution().utc_valid);

    REQUIRE(parse(parser, rmc_at("123520.5")));
    CHECK(parser.solution().utc_ms == 500);

    REQUIRE(parse(parser, rmc_at("123520")));
    CHECK(parser.solution().utc_ms == 0);
}

TEST_CASE("gnss: a GGA and an RMC are one solution only when they name the same instant") {
    NmeaParser parser;
    REQUIRE(parse(parser, gga_at("123519.500")));
    REQUIRE(parse(parser, rmc_at("123519.500")));
    CHECK(parser.same_epoch());

    REQUIRE(parse(parser, rmc_at("123520.000")));
    CHECK_FALSE(parser.same_epoch());

    REQUIRE(parse(parser, gga_at("123520.500")));
    REQUIRE(parse(parser, rmc_at("123520.500")));
    CHECK(parser.same_epoch());
}

TEST_CASE("gnss: a locked PPS edge and the solution's milliseconds date a .500 solution exactly") {
    GnssSolution solution{};
    solution.pps_latency_ms = 28;
    solution.utc_ms = 500;
    CHECK(solution_instant_ms(solution, 10'580, 10'000, true) == 10'500);

    CHECK(solution_instant_ms(solution, 11'070, 11'000, true) == 10'500);
}

TEST_CASE("gnss: an anchored solution is dated by its own UTC second, however late it lands") {
    GnssSolution solution{};
    solution.utc_valid = true;
    solution.utc_s = 1000;
    CHECK(anchored_instant_ms(solution, 11'070, 10'000, 1000) == 10'000u);

    solution.utc_ms = 500;
    CHECK(anchored_instant_ms(solution, 11'570, 10'000, 1000) == 10'500u);

    solution.utc_s = 1001;
    CHECK(anchored_instant_ms(solution, 11'570, 10'000, 1000) == 11'500u);
}

TEST_CASE("gnss: an anchor dates nothing it puts after its arrival, and an old solution old") {
    GnssSolution solution{};
    solution.utc_valid = true;
    solution.utc_s = 1002;
    CHECK_FALSE(anchored_instant_ms(solution, 11'070, 10'000, 1000).has_value());
    solution.utc_s = 990;
    CHECK(anchored_instant_ms(solution, 11'070, 10'000, 1000) == 0u);
    solution.utc_s = 1000;
    CHECK_FALSE(anchored_instant_ms(solution, 11'070, 10'000, 0).has_value());
    solution.utc_valid = false;
    CHECK_FALSE(anchored_instant_ms(solution, 11'070, 10'000, 1000).has_value());
}

TEST_CASE("gnss: past a missed edge a solution keeps the phase its stamp names") {
    GnssSolution solution{};
    solution.pps_latency_ms = 28;
    solution.utc_ms = 500;
    CHECK(solution_instant_ms(solution, 11'570, 10'000, true) == 11'500u);
    CHECK(solution_instant_ms(solution, 12'550, 10'000, true) == 12'500u);
}

TEST_CASE("gnss: a GGA and an RMC that name no time are one pair with no solution") {
    NmeaParser parser;
    REQUIRE(parse(parser, gga_at("123519.500")));
    REQUIRE(parse(parser, rmc_at("123519.500")));
    const char* gga = "$GNGGA,,,,,,0,00,25.5,,,,,,*64";
    const char* rmc = "$GNRMC,,V,,,,,,,,,,N,V*37";
    parser.parse_line(gga, static_cast<int>(strlen(gga)));
    REQUIRE(parser.parse_line(rmc, static_cast<int>(strlen(rmc))));
    CHECK(parser.same_epoch());
    CHECK(parser.stamp_ms() == -1);
    CHECK_FALSE(parser.solution().fix_valid);
}

TEST_CASE("gnss: a torn GGA that names a time pairs with no RMC") {
    NmeaParser parser;
    const std::string torn = checksummed("GPGGA,123520.000,4807.038,N,0113");
    parser.parse_line(torn.c_str(), static_cast<int>(torn.size()));
    REQUIRE(parse(parser, rmc_at("123520.000")));
    CHECK_FALSE(parser.same_epoch());
}

TEST_CASE("gnss: a leap second's 23:59:60 is a valid UTC, which the 00:00:00 after it repeats") {
    NmeaParser parser;
    REQUIRE(parse(parser, rmc_on("235959.000", "311216")));
    CHECK(parser.solution().utc_s == 1483228799u);
    REQUIRE(parse(parser, rmc_on("235960.000", "311216")));
    CHECK(parser.solution().utc_valid);
    CHECK(parser.solution().utc_s == 1483228800u);
    CHECK(parser.solution().utc_ms == 0);
    REQUIRE(parse(parser, rmc_on("000000.000", "010117")));
    CHECK(parser.solution().utc_s == 1483228800u);
}
