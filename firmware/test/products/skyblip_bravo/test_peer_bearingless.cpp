#include <cstdint>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "protocols/adsb/squitter.h"
#include "test/support/bravo_served.h"

using namespace skyblip;

namespace {

constexpr uint32_t kAircraft = 0x3C6586;
constexpr uint32_t kModeS = 0x3A0001;
constexpr int32_t kModeSFt = 3500;

struct Sky {
    Served served{};

    explicit Sky(uint32_t aircraft_address = kAircraft) {
        served.rig.product.settings().aircraft_address = aircraft_address;
        served.seconds(2, true, nullptr);
    }

    void hear_mode_s(uint32_t address, int32_t altitude_ft) {
        served.rig.hear_mode_s(adsb::all_call(address, 5));
        served.rig.hear_mode_s(adsb::altitude_reply(address, altitude_ft));
    }

    void seconds_hearing(uint32_t seconds, uint32_t address, int32_t altitude_ft,
                         int32_t climb_ft = 0) {
        for (uint32_t i = 0; i < seconds; i++) {
            hear_mode_s(address, altitude_ft + static_cast<int32_t>(i) * climb_ft);
            served.second(true, nullptr);
        }
    }

    std::vector<std::string> bearingless_of(uint32_t address) const {
        std::vector<std::string> out;
        for (const std::string& frame : served.observations_of(address))
            if (field(frame, "latitude_1e7").empty()) out.push_back(frame);
        return out;
    }
};

}

TEST_CASE(
    "bravo peer: a Mode S transponder held 5 s goes to the Go with its altitude, no position" *
    doctest::test_suite("main")) {
    Sky sky;
    sky.seconds_hearing(4, kModeS, kModeSFt);
    CHECK(sky.bearingless_of(kModeS).empty());

    sky.seconds_hearing(2, kModeS, kModeSFt);
    const std::vector<std::string> sent = sky.bearingless_of(kModeS);
    REQUIRE(sent.size() == 1);
    CHECK(field(sent[0], "pressure_altitude_ft") == std::to_string(kModeSFt));
    CHECK(field(sent[0], "longitude_1e7").empty());
    CHECK(std::stoul(field(sent[0], "at_s")) >= sky.served.utc_s() - 2);
    CHECK(std::stoul(field(sent[0], "at_s")) <= sky.served.utc_s());
}

TEST_CASE("bravo peer: the same altitude goes again every 10 s, a new one after a second") {
    Sky level;
    level.seconds_hearing(26, kModeS, kModeSFt);
    CHECK(level.bearingless_of(kModeS).size() == 3);

    Sky climbing;
    climbing.seconds_hearing(10, kModeS, kModeSFt, 100);
    CHECK(climbing.bearingless_of(kModeS).size() >= 5);
}

TEST_CASE("bravo peer: no transponder goes without a position until our own address is known") {
    Sky unset(bravo::kAircraftAddressUnset);
    unset.seconds_hearing(8, kModeS, kModeSFt);
    CHECK(unset.bearingless_of(kModeS).empty());

    Sky own;
    own.seconds_hearing(8, kAircraft, kModeSFt);
    CHECK(own.served.observations_of(kAircraft).empty());
}

TEST_CASE("bravo peer: an ADS-B aircraft Bravo places never goes without its position") {
    Sky sky;
    for (int second = 0; second < 8; second++) {
        sky.served.rig.hear_aircraft(kModeS, 2000);
        sky.served.rig.hear_mode_s(adsb::altitude_reply(kModeS, BravoRig::kAltitudeFt));
        sky.served.second(true, nullptr);
    }
    CHECK_FALSE(sky.served.observations_of(kModeS).empty());
    CHECK(sky.bearingless_of(kModeS).empty());
}

TEST_CASE("bravo peer: a transponder heard with no new altitude is sent no more") {
    Sky sky;
    sky.seconds_hearing(6, kModeS, kModeSFt);
    REQUIRE_FALSE(sky.bearingless_of(kModeS).empty());
    size_t at_twenty = 0;
    for (int second = 0; second < 40; second++) {
        if (second == 20) at_twenty = sky.bearingless_of(kModeS).size();
        sky.served.rig.hear_mode_s(adsb::all_call(kModeS, 5));
        sky.served.second(true, nullptr);
    }
    CHECK(sky.bearingless_of(kModeS).size() == at_twenty);
}

TEST_CASE("bravo peer: an old reading sent late is followed at once by the next one heard") {
    Sky sky(bravo::kAircraftAddressUnset);
    sky.seconds_hearing(1, kModeS, kModeSFt);
    for (int second = 0; second < 24; second++) {
        sky.served.rig.hear_mode_s(adsb::all_call(kModeS, 5));
        sky.served.second(true, nullptr);
    }
    sky.served.rig.product.settings().aircraft_address = kAircraft;
    sky.served.second(true, nullptr);
    const std::vector<std::string> late = sky.bearingless_of(kModeS);
    REQUIRE(late.size() == 1);
    CHECK(std::stoul(field(late[0], "at_s")) + 20 < sky.served.utc_s());

    sky.seconds_hearing(1, kModeS, kModeSFt);
    const std::vector<std::string> sent = sky.bearingless_of(kModeS);
    REQUIRE(sent.size() == 2);
    CHECK(std::stoul(field(sent[1], "at_s")) + 2 >= sky.served.utc_s());
}
