#include <algorithm>
#include <iterator>
#include <string>

#include "core/protocol/nmea_out.h"
#include "doctest/doctest.h"
#include "protocols/adsb/squitter.h"
#include "test/support/bravo_rig.h"

using namespace skyblip;

namespace {

constexpr uint32_t kAircraft = 0x3C6586;
constexpr uint32_t kModeS = 0x3A0001;

std::string field(const std::string& sentence, int index) {
    size_t at = 0;
    for (int i = 0; i < index; i++) at = sentence.find(',', at) + 1;
    return sentence.substr(at, sentence.find_first_of(",*", at) - at);
}

bool pflaa_names(BravoRig& rig, uint32_t address) {
    char hex[7];
    for (int i = 0; i < 6; i++) hex[i] = "0123456789ABCDEF"[(address >> (20 - 4 * i)) & 0xF];
    hex[6] = 0;
    for (const std::string& sentence : rig.sentences())
        if (sentence.rfind("$PFLAA", 0) == 0 && sentence.find(hex) != std::string::npos)
            return true;
    return false;
}

void seconds_hearing_mode_s(BravoRig& rig, int seconds) {
    for (int second = 0; second < seconds; second++) {
        rig.hear_mode_s(adsb::all_call(kModeS, 5));
        rig.hear_mode_s(adsb::altitude_reply(kModeS, BravoRig::kAltitudeFt));
        rig.seconds_with_fix(1);
    }
}

}

TEST_CASE("bravo: with a fix an aircraft heard on 1090 MHz reaches the phone as $PFLAA" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link();
    rig.seconds_with_fix(3);
    rig.hear_aircraft(kAircraft, 2000);
    rig.seconds_with_fix(2);

    CHECK(rig.state().traffic.count() == 1);
    CHECK(pflaa_names(rig, kAircraft));
    CHECK(field(rig.last_of("$PFLAU"), 3) != "0");
    CHECK(rig.count_of("$GPRMC") >= 2);
    CHECK(rig.count_of("$GPGGA") >= 2);
}

TEST_CASE("bravo: an airliner 200 km away at FL350 reaches the phone as $PFLAA") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link();
    rig.seconds_with_fix(3);
    rig.hear_aircraft(kAircraft, 200000, 35000);
    rig.seconds_with_fix(2);

    CHECK(rig.state().traffic.count() == 1);
    CHECK(pflaa_names(rig, kAircraft));
}

TEST_CASE("bravo: without a fix it says GPS 0, sends no $PFLAA and keeps decoding" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link();
    rig.seconds_blind(3);
    rig.hear_aircraft(kAircraft, 2000);
    rig.seconds_blind(2);

    CHECK(rig.product.adsb().folded() == 2);
    CHECK(rig.product.adsb().assembly().count() == 1);
    CHECK_FALSE(pflaa_names(rig, kAircraft));
    CHECK(field(rig.last_of("$PFLAU"), 3) == "0");
    CHECK(rig.lamp() == indication::Condition::NoFixLinked);
}

TEST_CASE("bravo: a fix that comes back does not make an aircraft heard before it fresh") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link();
    rig.seconds_blind(2);
    rig.hear_aircraft(kAircraft, 2000);
    rig.seconds_blind(3);
    rig.platform.link().clear();
    rig.seconds_with_fix(3);
    CHECK_FALSE(pflaa_names(rig, kAircraft));

    rig.hear_aircraft(kAircraft, 2000);
    rig.seconds_with_fix(2);
    CHECK(pflaa_names(rig, kAircraft));
}

TEST_CASE("bravo: the aircraft's own transponder, named by aircraft address, is never traffic" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.product.settings().aircraft_address = kAircraft;
    rig.seconds_with_fix(2);
    rig.hear_aircraft(kAircraft, 500);
    rig.hear_aircraft(0x4CA2B1, 3000);
    rig.seconds_with_fix(2);

    CHECK(rig.product.adsb().assembly().count() == 1);
    CHECK(rig.state().traffic.find(adsl::kAddressTableIcao, kAircraft) < 0);
    CHECK(rig.state().traffic.count() == 1);
}

TEST_CASE("bravo: a frame that fails its parity is counted as crc") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(1);
    adsb::Squitter frame = adsb::airborne_position(kAircraft, 0, 48.51, 8.5, false, 1800);
    adsb::seal(frame.bytes);
    frame.bytes[5] ^= 0x70;
    const AdsbAir air = [&] {
        AdsbAir out;
        out.chips[0] = kAdsbPreambleAir[0];
        out.chips[1] = kAdsbPreambleAir[1];
        adsb::chips_of(frame.bytes, out.chips + sizeof(kAdsbPreambleAir));
        return out;
    }();
    rig.platform.radio().receive_air(air.chips, sizeof(air.chips), -87);
    rig.seconds_with_fix(1);

    CHECK(rig.product.adsb().crc() == 1);
    CHECK(rig.product.adsb().unsupported() == 0);
    CHECK(rig.product.adsb().folded() == 0);
}

TEST_CASE("bravo: a sound DF17 of a type the decoder skips is counted unsupported, not crc") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(1);
    rig.hear(adsb::squitter(kAircraft, 0, 28));
    rig.seconds_with_fix(1);

    CHECK(rig.product.adsb().unsupported() == 1);
    CHECK(rig.product.adsb().crc() == 0);
}

TEST_CASE(
    "bravo: an aircraft heard with no level carries none, and one heard with a level keeps it") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    for (bool odd : {false, true}) {
        adsb::Squitter frame = adsb::airborne_position(kAircraft, 0, 48.51, 8.5, odd, 1800);
        adsb::seal(frame.bytes);
        events::AdsbFrame heard{};
        heard.at_us = rig.platform.clock().microseconds();
        heard.rssi_valid = false;
        std::copy(std::begin(frame.bytes), std::end(frame.bytes), heard.bytes.begin());
        rig.product.adsb_frames().push(heard);
        rig.step();
    }
    rig.seconds_with_fix(1);
    const int slot = rig.state().traffic.find(adsl::kAddressTableIcao, kAircraft);
    REQUIRE(slot >= 0);
    CHECK_FALSE(rig.state().traffic.at(slot)->observation.rssi_valid);

    rig.hear_aircraft(0x4CA2B1, 2000);
    rig.seconds_with_fix(1);
    const int other = rig.state().traffic.find(adsl::kAddressTableIcao, 0x4CA2B1);
    REQUIRE(other >= 0);
    CHECK(rig.state().traffic.at(other)->observation.rssi_valid);
    CHECK(rig.state().traffic.at(other)->observation.rssi_dbm == -70);
}

TEST_CASE(
    "bravo: a Mode S transponder held 5 s reaches the phone as FLARM's non-directional target" *
    doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.product.settings().aircraft_address = kAircraft;
    rig.raise_link();
    seconds_hearing_mode_s(rig, 4);
    CHECK_FALSE(pflaa_names(rig, kModeS));

    seconds_hearing_mode_s(rig, 3);
    const std::string sentence = rig.last_of("$PFLAA");
    CHECK(field(sentence, 1) == "0");
    CHECK(field(sentence, 2) == std::to_string(protocol::kNonDirectionalDistanceM));
    CHECK(field(sentence, 3).empty());
    CHECK(field(sentence, 6) == "3A0001");
    CHECK(field(sentence, 13) == "6");
    CHECK(rig.state().traffic.count() == 0);
}

TEST_CASE("bravo: no Mode S transponder reaches the phone until our own address is known") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link();
    seconds_hearing_mode_s(rig, 8);
    CHECK(rig.count_of("$PFLAA") == 0);
}

TEST_CASE("bravo: a non-position frame for an aged-out aircraft does not evict a live aircraft") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.hear_aircraft(kAircraft, 2000);
    rig.seconds_with_fix(1);
    REQUIRE(rig.state().traffic.find(adsl::kAddressTableIcao, kAircraft) >= 0);

    rig.seconds_with_fix(traffic::kAirborneTargetForgetS + 2);
    REQUIRE(rig.state().traffic.find(adsl::kAddressTableIcao, kAircraft) < 0);
    REQUIRE(rig.product.adsb().assembly().holds(kAircraft));
    const uint32_t positions_before = rig.product.adsb().positions();

    rig.hear(adsb::ground_velocity(kAircraft, 5, 80, 10, 0, 0));
    rig.run_for(100);
    CHECK(rig.product.adsb().positions() == positions_before);
    CHECK(rig.state().traffic.count() == 0);

    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++)
        rig.hear_aircraft(0x400000u + static_cast<uint32_t>(i), 20000.0 + 1000.0 * i);
    rig.seconds_with_fix(1);
    REQUIRE(rig.state().traffic.count() == traffic::TrafficTable::kMaxTargets);
    const uint32_t farthest = 0x400000u + traffic::TrafficTable::kMaxTargets - 1;
    REQUIRE(rig.state().traffic.find(adsl::kAddressTableIcao, farthest) >= 0);

    const uint32_t positions_full = rig.product.adsb().positions();
    rig.hear(adsb::ground_velocity(kAircraft, 5, 80, 10, 0, 0));
    rig.run_for(100);

    CHECK(rig.product.adsb().positions() == positions_full);
    CHECK(rig.state().traffic.count() == traffic::TrafficTable::kMaxTargets);
    CHECK(rig.state().traffic.find(adsl::kAddressTableIcao, farthest) >= 0);
    CHECK(rig.state().traffic.find(adsl::kAddressTableIcao, kAircraft) < 0);
}

TEST_CASE(
    "bravo: DF18 CF 0 reaches $PFLAA as ICAO and DF18 CF 1 as non-ICAO without bearingless "
    "duplicates" *
    doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.product.settings().aircraft_address = 0x400001;
    rig.raise_link();
    rig.seconds_with_fix(2);

    const uint32_t cf0_address = 0x40621D;
    const uint32_t cf1_address = 0xF12345;
    rig.hear(adsb::non_transponder(adsb::identification(cf0_address, 0, 4, 1, "GABCD"), 0));
    rig.hear(
        adsb::non_transponder(adsb::airborne_position(cf0_address, 0, 48.51, 8.5, false, 2400), 0));
    rig.hear(
        adsb::non_transponder(adsb::airborne_position(cf0_address, 0, 48.51, 8.5, true, 2400), 0));

    rig.hear(adsb::non_transponder(adsb::identification(cf1_address, 0, 4, 1, "GPORT"), 1));
    rig.hear(adsb::non_transponder(
        adsb::airborne_position(cf1_address, 0, 48.52, 8.5, false, BravoRig::kAltitudeFt), 1));
    rig.hear(adsb::non_transponder(
        adsb::airborne_position(cf1_address, 0, 48.52, 8.5, true, BravoRig::kAltitudeFt), 1));

    rig.seconds_with_fix(6);

    CHECK(rig.state().traffic.find(adsl::kAddressTableIcao, cf0_address) >= 0);
    CHECK(rig.state().traffic.find(adsl::kAddressTableRandom, cf1_address) >= 0);
    CHECK(rig.product.adsb().transponders().count() == 1);

    std::string cf0_pflaa;
    std::string cf1_pflaa;
    bool cf1_bearingless = false;
    for (const std::string& sentence : rig.sentences()) {
        if (sentence.rfind("$PFLAA,", 0) != 0) continue;
        if (sentence.find("40621D") != std::string::npos) cf0_pflaa = sentence;
        if (sentence.find("F12345") != std::string::npos) {
            if (field(sentence, 13) == "6")
                cf1_bearingless = true;
            else
                cf1_pflaa = sentence;
        }
    }
    REQUIRE_FALSE(cf0_pflaa.empty());
    CHECK(field(cf0_pflaa, 5) == "1");
    CHECK(field(cf0_pflaa, 6) == "40621D!GABCD");
    CHECK(field(cf0_pflaa, 13) == "1");

    REQUIRE_FALSE(cf1_pflaa.empty());
    CHECK(field(cf1_pflaa, 5) == "2");
    CHECK(field(cf1_pflaa, 6) == "F12345!GPORT");
    CHECK(field(cf1_pflaa, 13) == "1");
    CHECK_FALSE(cf1_bearingless);
}
