#include <cstring>

#include "core/uplink/metar_report.h"
#include "doctest/doctest.h"

using namespace skyblip;

TEST_CASE("metar report: formats station coordinates into the server query path" *
          doctest::test_suite("main")) {
    char path[uplink::kMetarPathBytes];
    const size_t bytes = uplink::format_metar_path(path, sizeof(path), 448283000, -7156000);
    REQUIRE(bytes > 0);
    CHECK(std::strcmp(path, "/briefing/skypost/metar?lat=44.8283&lon=-0.7156") == 0);
    CHECK(uplink::format_metar_path(path, 10, 448283000, -7156000) == 0);
}

TEST_CASE("metar report: parses a valid server JSON reply and ignores extra fields" *
          doctest::test_suite("main")) {
    const char json[] =
        R"({"icao":"LFBD","distance_km":2,"observed_utc_s":1798243200,"qnh_hpa":1034,"raw":"AUTO LFBD 260000Z 06006KT 9999 OVC005 07/07 Q1034"})";
    ports::MetarReport report{};
    REQUIRE(uplink::parse_metar_report(json, sizeof(json) - 1, report) == Status::Ok);
    CHECK(std::strcmp(report.icao, "LFBD") == 0);
    CHECK(report.distance_km == 2);
    CHECK(report.observed_utc_s == 1798243200u);
    CHECK(report.qnh_hpa == 1034);
}

TEST_CASE("metar report: rejects missing fields, bad ICAO codes and out-of-range QNH") {
    const char* bad[] = {
        "",
        "{}",
        R"({"icao":"LFBD","observed_utc_s":1798243200})",
        R"({"icao":"lfbd","observed_utc_s":1798243200,"qnh_hpa":1034})",
        R"({"icao":"LFBD","observed_utc_s":1798243200,"qnh_hpa":1200})",
        R"({"icao":"LFBD","observed_utc_s":0,"qnh_hpa":1034})",
        R"({"icao":"LFBD","observed_utc_s":1798243200,"qnh_hpa":1034,"raw":"unterminated)",
        R"({"icao":"LFBD","observed_utc_s":1798243200,"qnh_hpa":1034,"qnh_hpa":1013})",
        R"({"icao":"LFBD","icao":"LFPO","observed_utc_s":1798243200,"qnh_hpa":1034})",
        R"({"icao":"LFBD","distance_km":2,"distance_km":5,"observed_utc_s":1798243200,"qnh_hpa":1034})",
        R"({"icao":"LFBD","observed_utc_s":1798243200,"observed_utc_s":1798243300,"qnh_hpa":1034})",
        R"({"extra":[1},"icao":"LFBD","observed_utc_s":1798243200,"qnh_hpa":1034})",
        R"({"icao":"LFBD","observed_utc_s":1798243200,"qnh_hpa":1034,"raw":"trailing\)",
    };
    for (const char* input : bad) {
        CAPTURE(input);
        ports::MetarReport report{};
        CHECK(uplink::parse_metar_report(input, std::strlen(input), report) == Status::Invalid);
    }
    ports::MetarReport report{};
    CHECK(uplink::parse_metar_report(nullptr, 10, report) == Status::Invalid);
}
