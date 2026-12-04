#include <cstdint>
#include <string>
#include <vector>

#include "core/traffic/bearingless.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/nearby.h"
#include "products/skyblip_go/pages/radar_bearingless.h"
#include "test/support/bravo_flight.h"
#include "test/support/glass_text.h"
#include "test/support/nearby_glass.h"

using namespace skyblip;

namespace {

constexpr uint32_t kModeS = 0x3C4B12;
constexpr int32_t kAboveFt = 400;

std::string mode_s(uint32_t second, int32_t altitude_ft = kAboveFt, uint32_t address = kModeS) {
    return "\"address\":" + std::to_string(address) +
           ",\"at_s\":" + std::to_string(utc_of(second)) +
           ",\"pressure_altitude_ft\":" + std::to_string(altitude_ft) +
           ",\"pressure_altitude_age_ms\":0";
}

std::vector<BravoStub::Recorded> mode_s_every(uint32_t from, uint32_t to, uint32_t step = 1) {
    std::vector<BravoStub::Recorded> recording;
    for (uint32_t second = from; second < to; second += step)
        recording.push_back({edge_ms_of(second) + 400, mode_s(second)});
    return recording;
}

bool corner_has_s(Flight& flight) {
    const int x = go::bearingless_column_x();
    return reads_in(flight.glass(), "S", x - 30, 0, x, 20);
}

}

TEST_CASE("bravo traffic: a transponder Bravo hears with no position is held apart, not placed" *
          doctest::test_suite("main")) {
    Flight flight(mode_s_every(2, 4));
    flight.fly(5);

    CHECK(flight.state().bearingless.count() == 1);
    CHECK(flight.state().traffic.find(adsl::kAddressTableIcao, kModeS) < 0);
    CHECK(flight.state().traffic.adsb_without_position() == 0);
    CHECK(flight.tango.service().folded() == 2);
    CHECK(corner_has_s(flight));
}

TEST_CASE("bravo traffic: the corner empties 30 s after Bravo's last reading") {
    Flight flight(mode_s_every(2, 3));
    flight.fly(4);
    REQUIRE(corner_has_s(flight));

    flight.fly(traffic::BearinglessTable::kBearinglessForgetS - 3);
    CHECK(corner_has_s(flight));
    flight.fly(3);
    CHECK_FALSE(corner_has_s(flight));
    CHECK(flight.state().bearingless.count() == 0);
}

TEST_CASE(
    "bravo traffic: a transponder Bravo also places is only on the radar, not in the corner") {
    std::vector<BravoStub::Recorded> recording = mode_s_every(2, 4);
    for (uint32_t second = 2; second < 6; second++)
        recording.push_back({edge_ms_of(second) + 300,
                             "\"address\":" + std::to_string(kModeS) + "," +
                                 heard_at(second, 100, 1500) + ",\"pressure_altitude_ft\":" +
                                 std::to_string(kAboveFt) + ",\"pressure_altitude_age_ms\":0"});
    Flight flight(recording);
    flight.fly(6);

    REQUIRE(flight.state().traffic.find(adsl::kAddressTableIcao, kModeS) >= 0);
    CHECK_FALSE(corner_has_s(flight));
}

TEST_CASE("bravo traffic: transponders far above keep no room from one at our height") {
    std::vector<BravoStub::Recorded> recording = mode_s_every(2, 3);
    for (uint32_t i = 0; i < traffic::BearinglessTable::kMaxBearingless; i++)
        recording.push_back({edge_ms_of(3) + 400 + i, mode_s(3, 9000, 0x3D0000 + i)});
    Flight flight(recording);
    flight.go().show(go::Page::Nearby);
    flight.fly(5);

    CHECK(flight.state().bearingless.count() == traffic::BearinglessTable::kMaxBearingless);
    CHECK(go::nearby_lists(flight.glass(), 'S', "3C4B12"));
}

TEST_CASE("bravo traffic: nearby lists the transponder Bravo cannot place first, as S") {
    Flight flight(mode_s_every(2, 6));
    flight.go().show(go::Page::Nearby);
    flight.fly(4);
    CHECK(go::nearby_lists(flight.glass(), 'S', "3C4B12"));
}

TEST_CASE(
    "bravo traffic: with MODE S off, neither the corner nor nearby show Bravo's transponders") {
    Flight flight(mode_s_every(2, 8));
    flight.go().settings().mode_s = false;
    flight.fly(5);
    CHECK(flight.state().bearingless.count() == 1);
    CHECK_FALSE(corner_has_s(flight));

    flight.go().show(go::Page::Nearby);
    flight.fly(2);
    CHECK_FALSE(go::nearby_lists(flight.glass(), 'S', "3C4B12"));
}
