#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

#include "doctest/doctest.h"
#include "protocols/ogn_aprs/frame.h"
#include "protocols/ogn_aprs/version.h"

using namespace skyblip;
using namespace skyblip::ogn_aprs;
using wire::Status;

namespace {

const std::string kFlarm =
    "FLRDDF99F>APRS,qAS,EDKA:/083448h5156.01N/00112.51W'096/076/A=001302 !W56! id06DDF99F "
    "-039fpm -0.2rot 6.0dB 0e -3.2kHz gps2x3";
const std::string kIcao =
    "ICA4B0E3A>OGFLR,qAS,Letzi:/165319h4711.75N\\00802.59E^327/149/A=006498 !W48! id0D4B0E3A "
    "-395fpm +0.1rot 9.5dB 0e +0.8kHz gps2x3";
const std::string kOgnTracker =
    "OGN8A5749>OGNTRK,OGNDELAY*,qAS,Rigi:/064146h4642.99N/00744.10Eg000/000/A=000955 !W12! "
    "id1F8A5749 +020fpm +1.3rot FL011.03 55.2dB 0e -6.2kHz gps6x5";

Status read(const std::string& line, Frame& out) {
    const std::unique_ptr<char[]> exact(new char[line.size()]);
    std::memcpy(exact.get(), line.data(), line.size());
    return parse(exact.get(), line.size(), out);
}

Frame parsed(const std::string& line) {
    Frame frame;
    CAPTURE(line);
    REQUIRE(read(line, frame) == Status::Ok);
    return frame;
}

std::string with(const std::string& comment) {
    return "FLRDDF99F>APRS,qAS,EDKA:/083448h5156.01N/00112.51W'" + comment;
}

std::string replaced(std::string line, const std::string& from, const std::string& to) {
    const size_t at = line.find(from);
    REQUIRE(at != std::string::npos);
    return line.replace(at, from.size(), to);
}

}

TEST_CASE("ogn_aprs frame: a FLARM line gives every field it carries" *
          doctest::test_suite("main")) {
    const Frame frame = parsed(kFlarm);
    CHECK(frame.address == 0xDDF99F);
    CHECK(int(frame.address_type) == int(kAddressTypeFlarm));
    CHECK(int(frame.aircraft_type) == 1);
    CHECK_FALSE(frame.no_track);
    CHECK_FALSE(frame.stealth);
    CHECK(int(frame.hh) == 8);
    CHECK(int(frame.mm) == 34);
    CHECK(int(frame.ss) == 48);
    CHECK(frame.latitude_1e7 == 519335833);
    CHECK(frame.longitude_1e7 == -12086000);
    CHECK(frame.altitude_valid);
    CHECK(frame.altitude_ft == 1302);
    CHECK(frame.track_valid);
    CHECK(frame.track_deg == 96);
    CHECK(frame.speed_valid);
    CHECK(frame.speed_kt == 76);
    CHECK(frame.climb_valid);
    CHECK(frame.climb_fpm == -39);
    CHECK(frame.turn_valid);
    CHECK(frame.turn_cdps == -60);
}

TEST_CASE("ogn_aprs frame: an ICAO address on a powered aircraft reads as such") {
    const Frame frame = parsed(kIcao);
    CHECK(frame.address == 0x4B0E3A);
    CHECK(int(frame.address_type) == int(kAddressTypeIcao));
    CHECK(int(frame.aircraft_type) == 3);
    CHECK(frame.track_deg == 327);
    CHECK(frame.speed_kt == 149);
    CHECK(frame.altitude_ft == 6498);
    CHECK(frame.climb_fpm == -395);
    CHECK(frame.turn_cdps == 30);
}

TEST_CASE("ogn_aprs frame: an OGN tracker on a paraglider reads as such") {
    const Frame frame = parsed(kOgnTracker);
    CHECK(frame.address == 0x8A5749);
    CHECK(int(frame.address_type) == int(kAddressTypeOgn));
    CHECK(int(frame.aircraft_type) == 7);
    CHECK(frame.altitude_ft == 955);
    CHECK(frame.climb_fpm == 20);
    CHECK(frame.turn_cdps == 390);
}

TEST_CASE("ogn_aprs frame: a course of 000 is unknown and 360 is north") {
    const Frame still = parsed(kOgnTracker);
    CHECK_FALSE(still.track_valid);
    CHECK(still.speed_valid);
    CHECK(still.speed_kt == 0);
    const Frame north = parsed(with("360/076/A=001302 id06DDF99F"));
    CHECK(north.track_valid);
    CHECK(north.track_deg == 0);
    CHECK_FALSE(parsed(with("361/076/A=001302 id06DDF99F")).track_valid);
}

TEST_CASE(
    "ogn_aprs frame: the precision digits move a position away from the equator and Greenwich") {
    const std::string bare = with("096/076/A=001302 id06DDF99F");
    const std::string fine = with("096/076/A=001302 !W99! id06DDF99F");
    const Frame coarse = parsed(bare);
    CHECK(parsed(fine).latitude_1e7 - coarse.latitude_1e7 == 1500);
    CHECK(parsed(fine).longitude_1e7 - coarse.longitude_1e7 == -1500);

    const std::string south = replaced(replaced(bare, "N/", "S/"), "W'", "E'");
    const std::string south_fine = replaced(replaced(fine, "N/", "S/"), "W'", "E'");
    CHECK(parsed(south).latitude_1e7 == -coarse.latitude_1e7);
    CHECK(parsed(south).longitude_1e7 == -coarse.longitude_1e7);
    CHECK(parsed(south_fine).latitude_1e7 - parsed(south).latitude_1e7 == -1500);
    CHECK(parsed(south_fine).longitude_1e7 - parsed(south).longitude_1e7 == 1500);
}

TEST_CASE("ogn_aprs frame: a precision extension that is not two digits is left out") {
    const Frame coarse = parsed(with("096/076/A=001302 id06DDF99F"));
    for (const char* token : {"!W5!", "!Wab!", "!X56!", "!W56", "!", "!W567!"}) {
        const Frame frame = parsed(with(std::string("096/076/A=001302 ") + token + " id06DDF99F"));
        CAPTURE(token);
        CHECK(frame.latitude_1e7 == coarse.latitude_1e7);
        CHECK(frame.longitude_1e7 == coarse.longitude_1e7);
    }
}

TEST_CASE("ogn_aprs frame: an altitude below the geoid is negative") {
    CHECK(parsed(with("096/076/A=-00050 id06DDF99F")).altitude_ft == -50);
}

TEST_CASE("ogn_aprs frame: a malformed altitude is no altitude, and the position still stands") {
    for (const char* altitude : {"/A=0013", "/A=00130x", "/A=", "/A=0013020", ""}) {
        CAPTURE(altitude);
        const Frame frame = parsed(with(std::string("096/076") + altitude + " id06DDF99F"));
        CHECK_FALSE(frame.altitude_valid);
        CHECK(frame.altitude_ft == 0);
        CHECK(frame.speed_kt == 76);
    }
}

TEST_CASE("ogn_aprs frame: a line without motion or rates claims none") {
    const Frame frame = parsed(with("/A=001302 id06DDF99F"));
    CHECK(frame.altitude_ft == 1302);
    CHECK_FALSE(frame.track_valid);
    CHECK_FALSE(frame.speed_valid);
    CHECK_FALSE(frame.climb_valid);
    CHECK_FALSE(frame.turn_valid);
}

TEST_CASE("ogn_aprs frame: a malformed rate is no rate") {
    const Frame frame = parsed(with("096/076/A=001302 id06DDF99F -x39fpm -0.rot +fpm +.2rot"));
    CHECK_FALSE(frame.climb_valid);
    CHECK_FALSE(frame.turn_valid);
}

TEST_CASE("ogn_aprs frame: the no-track and stealth bits are read, each on its own" *
          doctest::test_suite("main")) {
    const Frame no_track = parsed(replaced(kFlarm, "id06", "id46"));
    CHECK(no_track.no_track);
    CHECK_FALSE(no_track.stealth);
    CHECK(int(no_track.aircraft_type) == 1);
    CHECK(int(no_track.address_type) == int(kAddressTypeFlarm));
    const Frame stealth = parsed(replaced(kFlarm, "id06", "id86"));
    CHECK(stealth.stealth);
    CHECK_FALSE(stealth.no_track);
}

TEST_CASE("ogn_aprs frame: an identity of another shape is refused, since it may hide a no-track") {
    Frame frame;
    for (const char* identity : {"id", "id06", "id06DDF99", "id06DDF99G", "id4744042121"}) {
        CAPTURE(identity);
        CHECK(read(with(std::string("096/076/A=001302 ") + identity), frame) == Status::Invalid);
    }
    CHECK(read(with("096/076/A=001302 id46DDF99F id06DDF99F"), frame) == Status::Invalid);
    CHECK(read(with("096/076/A=001302 id86DDF99F id06DDF99F"), frame) == Status::Invalid);
}

TEST_CASE("ogn_aprs frame: without an identity the callsign names the address and its type") {
    const std::string body = ">APRS,qAS,EDKA:/083448h5156.01N/00112.51W'096/076/A=001302";
    CHECK(parsed("FLRDDF99F" + body).address == 0xDDF99F);
    CHECK(int(parsed("FLRDDF99F" + body).address_type) == int(kAddressTypeFlarm));
    CHECK(int(parsed("ICA4B0E3A" + body).address_type) == int(kAddressTypeIcao));
    CHECK(int(parsed("OGN8A5749" + body).address_type) == int(kAddressTypeOgn));
    CHECK(int(parsed("FNT114E5B" + body).address_type) == int(kAddressTypeRandom));
    Frame frame;
    CHECK(read("DG1ABC" + body, frame) == Status::Invalid);
    CHECK(read("FLRDDF99" + body, frame) == Status::Invalid);
    CHECK(read("FLRZZZZZZ" + body, frame) == Status::Invalid);
}

TEST_CASE("ogn_aprs frame: receivers, weather stations and server comments are not aircraft") {
    Frame frame;
    for (const char* line :
         {"# aprsc 2.1.4-g408ed49 17 Mar 2018 09:30:36 GMT GLIDERN1 37.187.40.234:14580",
          "LILH>OGNSDR,TCPIP*,qAC,GLIDERN2:/132201h4457.61NI00900.58E&/A=000423",
          "LILH>OGNSDR,TCPIP*,qAC,GLIDERN2:>132201h v0.2.7.RPI-GPU CPU:0.7 RAM:770.2/968.2MB",
          "FNT08BDF6>OGNFNT,qAS,Hoernle:/222245h4803.92N/00800.93E_292/005g010t030h00b65526 5.2dB",
          "EDKA>APRS,qAS,GLIDERN1:!5156.01N/00112.51W'096/076/A=001302"}) {
        CAPTURE(line);
        CHECK(read(line, frame) == Status::Unsupported);
        CHECK(frame.address == 0);
    }
}

TEST_CASE("ogn_aprs frame: a position or time out of its range is refused") {
    Frame frame;
    const std::pair<const char*, const char*> broken[] = {
        {"5156.01N", "9000.01N"},   {"5156.01N", "5160.01N"},   {"5156.01N", "51 6.01N"},
        {"5156.01N", "5156,01N"},   {"5156.01N", "5156.01E"},   {"00112.51W", "18000.01W"},
        {"00112.51W", "00160.51W"}, {"00112.51W", "00112.51N"}, {"00112.51W", "-0112.51W"},
        {"083448h", "243448h"},     {"083448h", "086048h"},     {"083448h", "083460h"},
        {"083448h", "083448z"},     {"083448h", "08a448h"},
    };
    for (const auto& [from, to] : broken) {
        CAPTURE(to);
        CHECK(read(replaced(kFlarm, from, to), frame) == Status::Invalid);
    }
    CHECK(
        parsed(replaced(replaced(kFlarm, "5156.01N", "9000.00N"), "!W56!", "!W00!")).latitude_1e7 ==
        900000000);
    CHECK(parsed(replaced(replaced(kFlarm, "00112.51W", "18000.00W"), "!W56!", "!W00!"))
              .longitude_1e7 == -1800000000);
    CHECK(read(replaced(kFlarm, "5156.01N", "9000.00N"), frame) == Status::Invalid);
    CHECK(read(replaced(kFlarm, "00112.51W", "18000.00W"), frame) == Status::Invalid);
    CHECK(read(with("096/076/A=001302 !W56! !W99! id06DDF99F"), frame) == Status::Invalid);
}

TEST_CASE("ogn_aprs frame: a line cut anywhere is read inside its bytes and never misread") {
    const Frame whole = parsed(kFlarm);
    const size_t position_end = kFlarm.find('\'') + 1;
    for (size_t length = 0; length < kFlarm.size(); length++) {
        CAPTURE(length);
        Frame frame;
        const Status status = read(kFlarm.substr(0, length), frame);
        if (length < position_end) CHECK(status != Status::Ok);
        if (status != Status::Ok) continue;
        CHECK(frame.address == whole.address);
        CHECK(std::abs(frame.latitude_1e7 - whole.latitude_1e7) <= 1500);
    }
    Frame frame;
    CHECK(parse(nullptr, 10, frame) == Status::Invalid);
}

TEST_CASE("ogn_aprs frame: a line ending is not part of the line") {
    CHECK(parsed(with("096/076/A=001302 id06DDF99F\r\n")).address == 0xDDF99F);
    CHECK(parsed(with("096/076/A=001302\r\n")).altitude_ft == 1302);
}

TEST_CASE("ogn_aprs frame: an ADS-L callsign prefix carries the 6-bit address table") {
    const std::string adsl_line =
        "A3A005AFE>OGADSL,qAS,EDKA:/083448h5156.01N/00112.51W'096/076/A=001302 !W56! id07005AFE "
        "-039fpm -0.2rot 6.0dB 0e -3.2kHz gps2x3";
    const Frame frame = parsed(adsl_line);
    CHECK(frame.address == 0x005AFE);
    CHECK(int(frame.address_type) == int(kAddressTypeOgn));
    CHECK(frame.adsl_table_valid);
    CHECK(int(frame.adsl_table) == 0x3A);

    CHECK_FALSE(parsed(replaced(adsl_line, "A3A005AFE", "A40005AFE")).adsl_table_valid);
    CHECK_FALSE(parsed(replaced(adsl_line, "A3A005AFE", "A3A005AFF")).adsl_table_valid);
    CHECK_FALSE(parsed(kFlarm).adsl_table_valid);
}

TEST_CASE("ogn_aprs version: the stack names what it reads") {
    CHECK(std::strcmp(kVersion, "0.1.0") == 0);
    CHECK(std::strcmp(kSpecification, "OGN APRS aircraft position lines") == 0);
}
