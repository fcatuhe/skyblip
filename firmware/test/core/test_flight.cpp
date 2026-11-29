#include <initializer_list>

#include "core/flight/ground.h"
#include "core/flight/state.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::flight;

namespace {

FlightSample solution(double speed_mps, uint16_t hdop_e2 = 90) {
    FlightSample sample{};
    sample.speed_mm_s = static_cast<int32_t>(speed_mps * 1000);
    sample.hdop_e2 = hdop_e2;
    sample.fix_valid = true;
    sample.speed_valid = true;
    return sample;
}

FlightSample no_speed() {
    FlightSample sample{};
    sample.fix_valid = true;
    return sample;
}

struct Stream {
    FlightMonitor monitor;
    uint32_t now_ms{0};

    FlightState hold(int seconds, double speed_mps, uint16_t hdop_e2 = 90) {
        FlightState state = monitor.state();
        for (int i = 0; i < seconds; i++) state = one(speed_mps, hdop_e2);
        return state;
    }

    FlightState one(double speed_mps, uint16_t hdop_e2 = 90) {
        now_ms += 1000;
        return monitor.update(solution(speed_mps, hdop_e2), now_ms);
    }

    FlightState unmoving(int seconds) {
        FlightState state = monitor.state();
        for (int i = 0; i < seconds; i++) {
            now_ms += 1000;
            state = monitor.update(no_speed(), now_ms);
        }
        return state;
    }

    FlightState blind(int seconds = 1) {
        FlightState state = monitor.state();
        for (int i = 0; i < seconds; i++) {
            now_ms += 1000;
            state = monitor.update(FlightSample{}, now_ms);
        }
        return state;
    }

    FlightState state() const { return monitor.state(); }
    bool rolling() const { return monitor.rolling(); }
};

}

TEST_CASE("flight: a takeoff is the speed no taxi holds, and it waits for nothing" *
          doctest::test_suite("main")) {
    Stream sky;
    REQUIRE(sky.hold(3, 0.0) == FlightState::Ground);

    CHECK(sky.hold(1, 6.0) == FlightState::Ground);
    CHECK(sky.hold(1, 11.0) == FlightState::Ground);
    CHECK(sky.hold(1, 12.0) == FlightState::Airborne);
}

TEST_CASE("flight: a taxi does not take off, and one bad solution does not either") {
    Stream sky;
    REQUIRE(sky.hold(3, 0.0) == FlightState::Ground);
    CHECK(sky.hold(30, 10.0) == FlightState::Ground);

    CHECK(sky.one(45.0) == FlightState::Ground);
    CHECK(sky.hold(20, 10.0) == FlightState::Ground);
}

TEST_CASE("flight: a landing is a standstill, and a fast rollout is not one yet" *
          doctest::test_suite("main")) {
    Stream sky;
    REQUIRE(sky.hold(3, 25.0) == FlightState::Airborne);

    CHECK(sky.hold(1, 20.0) == FlightState::Airborne);
    CHECK(sky.hold(1, 8.0) == FlightState::Airborne);
    CHECK(sky.hold(1, 2.0) == FlightState::Airborne);
    CHECK(sky.hold(1, 0.5) == FlightState::Ground);
}

TEST_CASE("flight: a taxi held for the landing hold is a landing, stop or no stop" *
          doctest::test_suite("main")) {
    Stream sky;
    REQUIRE(sky.hold(3, 25.0) == FlightState::Airborne);

    CHECK(sky.hold(10, 5.0) == FlightState::Airborne);
    CHECK(sky.hold(1, 5.0) == FlightState::Ground);
    CHECK(sky.rolling());

    CHECK(sky.hold(60, 6.0) == FlightState::Ground);
    CHECK(sky.rolling());
}

TEST_CASE("flight: a fast roll through the airfield does not land the aircraft") {
    Stream sky;
    REQUIRE(sky.hold(3, 25.0) == FlightState::Airborne);

    CHECK(sky.hold(120, 10.0) == FlightState::Airborne);
    CHECK(sky.hold(1, 25.0) == FlightState::Airborne);
}

TEST_CASE("flight: a circle that dips below the taxi ceiling is not a landing") {
    Stream sky;
    REQUIRE(sky.hold(3, 25.0) == FlightState::Airborne);

    for (int circle = 0; circle < 5; circle++) {
        CHECK(sky.hold(9, 5.0) == FlightState::Airborne);
        CHECK(sky.hold(16, 35.0) == FlightState::Airborne);
    }
}

TEST_CASE("flight: an outage does not count towards the landing hold") {
    Stream sky;
    REQUIRE(sky.hold(3, 25.0) == FlightState::Airborne);

    CHECK(sky.hold(10, 4.0) == FlightState::Airborne);
    CHECK(sky.blind(30) == FlightState::Unknown);
    CHECK(sky.hold(10, 4.0) == FlightState::Airborne);
    CHECK(sky.hold(1, 4.0) == FlightState::Ground);
}

TEST_CASE("flight: a fix nobody should trust does not take off on its own") {
    Stream sky;
    REQUIRE(sky.hold(3, 0.0, 3000) == FlightState::Ground);
    CHECK(sky.hold(20, 12.0, 3000) == FlightState::Ground);

    CHECK(sky.hold(1, 12.0, 90) == FlightState::Airborne);
}

TEST_CASE("flight: the dilution of precision cannot land an aircraft") {
    CHECK_FALSE(flight_evidence(solution(12.0, 3000)));
    CHECK_FALSE(ground_evidence(solution(12.0, 3000)));
    CHECK(flight_evidence(solution(12.0, 90)));

    CHECK_FALSE(flight_evidence(solution(11.9)));
    CHECK(ground_evidence(solution(0.9)));
    CHECK_FALSE(ground_evidence(solution(1.2)));
    CHECK(flight_evidence(solution(12.0, 0)));
}

TEST_CASE("flight: a parked receiver's noise is not a taxi, and a slowing taxi still is") {
    Stream sky;
    REQUIRE(sky.hold(3, 0.2) == FlightState::Ground);
    CHECK_FALSE(sky.rolling());

    CHECK_FALSE(sky.hold(5, 1.25) == FlightState::Airborne);
    CHECK_FALSE(sky.rolling());

    sky.one(2.0);
    CHECK(sky.rolling());

    sky.hold(5, 1.25);
    CHECK(sky.rolling());

    sky.hold(2, 0.75);
    CHECK_FALSE(sky.rolling());
}

TEST_CASE("flight: an outage leaves the aircraft rolling as it was") {
    Stream sky;
    REQUIRE(sky.one(6.0) == FlightState::Ground);
    REQUIRE(sky.rolling());

    CHECK(sky.blind() == FlightState::Unknown);
    CHECK(sky.rolling());
}

TEST_CASE("flight: a device switched on in the air says so at once") {
    Stream airborne;
    CHECK(airborne.one(30.0) == FlightState::Airborne);

    Stream rolling;
    CHECK(rolling.one(6.0) == FlightState::Ground);

    Stream parked;
    CHECK(parked.one(0.4) == FlightState::Ground);
}

TEST_CASE("flight: no fix is not a landing") {
    Stream sky;
    REQUIRE(sky.hold(3, 30.0) == FlightState::Airborne);

    CHECK(sky.blind() == FlightState::Unknown);
    CHECK(sky.state() == FlightState::Airborne);

    CHECK(sky.one(30.0) == FlightState::Airborne);
}

TEST_CASE(
    "flight: a fix with no ground speed keeps its state for a landing hold, then is unknown") {
    Stream sky;
    CHECK(sky.unmoving(5) == FlightState::Unknown);
    REQUIRE(sky.hold(3, 30.0) == FlightState::Airborne);

    CHECK(sky.unmoving(10) == FlightState::Airborne);
    CHECK(sky.unmoving(1) == FlightState::Unknown);
    CHECK(sky.state() == FlightState::Airborne);
    CHECK(sky.hold(9, 4.0) == FlightState::Airborne);
    CHECK(sky.unmoving(1) == FlightState::Airborne);
    CHECK(sky.hold(9, 4.0) == FlightState::Airborne);

    REQUIRE(sky.hold(1, 0.0) == FlightState::Ground);
    CHECK(sky.unmoving(10) == FlightState::Ground);
    CHECK(sky.unmoving(20) == FlightState::Unknown);
}

TEST_CASE("flight: the first solution after an outage is not judged as a jerk") {
    Stream sky;
    REQUIRE(sky.hold(3, 0.0) == FlightState::Ground);

    REQUIRE(sky.blind() == FlightState::Unknown);
    CHECK(sky.one(30.0) == FlightState::Airborne);
}

TEST_CASE("flight: only the two ADS-L G.1.2 codes name a state, every other value is unknown") {
    CHECK(state_from(static_cast<uint8_t>(FlightState::Ground)) == FlightState::Ground);
    CHECK(state_from(static_cast<uint8_t>(FlightState::Airborne)) == FlightState::Airborne);
    CHECK(state_from(static_cast<uint8_t>(FlightState::Unknown)) == FlightState::Unknown);
    CHECK(airborne(static_cast<uint8_t>(FlightState::Airborne)));
    CHECK_FALSE(airborne(static_cast<uint8_t>(FlightState::Ground)));

    for (uint16_t code = 3; code < 256; code++)
        CHECK(state_from(static_cast<uint8_t>(code)) == FlightState::Unknown);
}

TEST_CASE("flight: a lost fix is not a landing, so the ground latch holds airborne" *
          doctest::test_suite("main")) {
    GroundLatch latch;
    CHECK(latch.state() == FlightState::Unknown);

    latch.update(FlightState::Ground);
    CHECK(latch.state() == FlightState::Ground);

    latch.update(FlightState::Unknown);
    CHECK(latch.state() == FlightState::Unknown);

    latch.update(FlightState::Airborne);
    latch.update(FlightState::Unknown);
    CHECK(latch.state() == FlightState::Airborne);

    latch.update(FlightState::Ground);
    CHECK(latch.state() == FlightState::Ground);
}

TEST_CASE("flight state: a craft that can hover is never announced landed, only undefined" *
          doctest::test_suite("main")) {
    const uint8_t on_ground = static_cast<uint8_t>(FlightState::Ground);
    const uint8_t airborne_code = static_cast<uint8_t>(FlightState::Airborne);
    const uint8_t undefined = static_cast<uint8_t>(FlightState::Unknown);
    for (const uint8_t hovers : {3, 5, 7, 8, 9, 10, 11, 12, 13, 15, 16, 17}) {
        CAPTURE(int(hovers));
        CHECK(announced_state(on_ground, hovers) == undefined);
        CHECK_FALSE(adsl::reduced_rate(announced_state(on_ground, hovers)));
        CHECK(announced_state(airborne_code, hovers) == airborne_code);
    }
    for (const uint8_t fixed_wing : {0, 1, 2, 4, 6, 14}) {
        CAPTURE(int(fixed_wing));
        CHECK(announced_state(on_ground, fixed_wing) == on_ground);
        CHECK(adsl::reduced_rate(announced_state(on_ground, fixed_wing)));
    }
}
