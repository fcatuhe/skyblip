#include <string>

#include "core/protocol/nmea_out.h"
#include "doctest/doctest.h"
#include "test/support/nmea_checksum.h"

using namespace skyblip;
using namespace skyblip::protocol;

TEST_CASE("nmea: LK8EX1 carries pressure, altitude, vario, temperature and the cell" *
          doctest::test_suite("main")) {
    char buffer[128];
    Lk8Ex1 lk8ex1{};
    lk8ex1.pressure_pa = 90000;
    lk8ex1.pressure_valid = true;
    lk8ex1.altitude_m = 988;
    lk8ex1.altitude_valid = true;
    lk8ex1.vario_cm_s = -125;
    lk8ex1.vario_valid = true;
    lk8ex1.temperature_c = -7;
    lk8ex1.temperature_valid = true;
    lk8ex1.battery_percent = 38;
    lk8ex1.battery_valid = true;

    const int written = format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    const std::string sentence(buffer, static_cast<size_t>(written));
    CHECK(sentence.rfind("$LK8EX1,90000,988,-125,-7,1038*", 0) == 0);
    CHECK(checksum_ok(sentence));
    CHECK(sentence.substr(sentence.size() - 2) == "\r\n");
}

TEST_CASE("nmea: LK8EX1 battery is a percentage plus 1000, never a bare percentage") {
    char buffer[128];
    Lk8Ex1 lk8ex1{};
    lk8ex1.battery_valid = true;

    lk8ex1.battery_percent = 0;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).find(",1000*") != std::string::npos);

    lk8ex1.battery_percent = 100;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).find(",1100*") != std::string::npos);

    for (int percent = 0; percent <= 255; percent++) {
        lk8ex1.battery_percent = static_cast<uint8_t>(percent);
        const int written = format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
        const std::string sentence(buffer, static_cast<size_t>(written));
        const size_t last = sentence.rfind(',');
        const long field = std::stol(sentence.substr(last + 1, sentence.find('*') - last - 1));
        CHECK(field >= 1000);
        CHECK(field <= 1100);
    }
}

TEST_CASE("nmea: LK8EX1 says 'not available' with the sentinel the protocol defines") {
    char buffer[128];
    Lk8Ex1 nothing{};
    const int written = format_lk8ex1(buffer, sizeof(buffer), nothing);
    const std::string sentence(buffer, static_cast<size_t>(written));
    CHECK(sentence.rfind("$LK8EX1,999999,99999,9999,99,999*", 0) == 0);
    CHECK(checksum_ok(sentence));

    Lk8Ex1 lk8ex1{};
    lk8ex1.pressure_pa = 101325;
    lk8ex1.pressure_valid = true;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,101325,99999,9999,99,999*", 0) == 0);

    lk8ex1 = Lk8Ex1{};
    lk8ex1.altitude_m = -300;
    lk8ex1.altitude_valid = true;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,999999,-300,9999,99,999*", 0) == 0);

    lk8ex1 = Lk8Ex1{};
    lk8ex1.vario_cm_s = 250;
    lk8ex1.vario_valid = true;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,999999,99999,250,99,999*", 0) == 0);

    lk8ex1 = Lk8Ex1{};
    lk8ex1.temperature_c = 21;
    lk8ex1.temperature_valid = true;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,999999,99999,9999,21,999*", 0) == 0);

    lk8ex1 = Lk8Ex1{};
    lk8ex1.battery_percent = 92;
    lk8ex1.battery_valid = true;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,999999,99999,9999,99,1092*", 0) == 0);
}

TEST_CASE("nmea: LK8EX1 clamps every field short of its own 'not available' value") {
    char buffer[128];
    Lk8Ex1 lk8ex1{};
    lk8ex1.pressure_valid = lk8ex1.altitude_valid = lk8ex1.vario_valid = lk8ex1.temperature_valid =
        true;
    lk8ex1.pressure_pa = 999999;
    lk8ex1.altitude_m = 99999;
    lk8ex1.vario_cm_s = 9999;
    lk8ex1.temperature_c = 99;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,999998,99998,9998,98,999*", 0) == 0);

    lk8ex1.pressure_pa = 0;
    lk8ex1.altitude_m = -32000;
    lk8ex1.vario_cm_s = -9999;
    lk8ex1.temperature_c = -100;
    format_lk8ex1(buffer, sizeof(buffer), lk8ex1);
    CHECK(std::string(buffer).rfind("$LK8EX1,0,-1000,-9998,-99,999*", 0) == 0);
}
