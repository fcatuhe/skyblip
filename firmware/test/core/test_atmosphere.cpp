#include <cmath>
#include <initializer_list>

#include "core/flight/atmosphere.h"
#include "core/units/units.h"
#include "doctest/doctest.h"

using namespace skyblip;

namespace {

double isa_altitude_cm(double pressure_pa) {
    return 44330.77 * (1.0 - std::pow(pressure_pa / 101325.0, 0.190263)) * 100.0;
}

int16_t climb_e8(int32_t climb_mm_s) { return to_climb_e8(MillimetresPerSecond(climb_mm_s)).value; }

}

TEST_CASE("atmosphere: the table agrees with the ICAO closed form") {
    for (uint32_t pressure_pa = 26000; pressure_pa <= 110000; pressure_pa += 137) {
        const int32_t got = flight::pressure_to_altitude_cm(pressure_pa);
        CHECK(std::abs(got - isa_altitude_cm(pressure_pa)) < 25.0);
    }
}

TEST_CASE("atmosphere: sea level is zero and the curve descends with pressure") {
    CHECK(std::abs(flight::pressure_to_altitude_cm(flight::kIsaSeaLevelPa)) < 25);

    int32_t previous = flight::pressure_to_altitude_cm(26000);
    for (uint32_t pressure_pa = 26500; pressure_pa <= 110000; pressure_pa += 500) {
        const int32_t altitude = flight::pressure_to_altitude_cm(pressure_pa);
        CHECK(altitude < previous);
        previous = altitude;
    }
}

TEST_CASE("atmosphere: out-of-range pressure clamps instead of wrapping") {
    CHECK(flight::pressure_to_altitude_cm(0) == flight::pressure_to_altitude_cm(26000));
    CHECK(flight::pressure_to_altitude_cm(1) == flight::pressure_to_altitude_cm(20000));
    CHECK(flight::pressure_to_altitude_cm(500000) == flight::pressure_to_altitude_cm(110000));
}

TEST_CASE("atmosphere: the inverse round-trips through the forward curve") {
    for (int32_t altitude_mm = -500000; altitude_mm <= 9000000; altitude_mm += 43210) {
        const uint32_t pressure_mpa = flight::altitude_mm_to_pressure_mpa(altitude_mm);
        CHECK(std::abs(flight::pressure_to_altitude_mm(pressure_mpa) - altitude_mm) <= 1);
    }
}

TEST_CASE("atmosphere: climb rate in mm/s, both signs") {
    int32_t climb_mm_s = 0;
    REQUIRE(flight::climb_mm_s_from_altitude(1010000, 1000000, 2000, climb_mm_s));
    CHECK(climb_mm_s == 5000);
    REQUIRE(flight::climb_mm_s_from_altitude(1000000, 1010000, 2000, climb_mm_s));
    CHECK(climb_mm_s == -5000);
    REQUIRE(flight::climb_mm_s_from_altitude(1000000, 1000000, 2000, climb_mm_s));
    CHECK(climb_mm_s == 0);
}

TEST_CASE("atmosphere: a rate finer than the ADS-L unit survives the measurement") {
    int32_t climb_mm_s = 0;
    REQUIRE(flight::climb_mm_s_from_altitude(1000120, 1000000, 1000, climb_mm_s));
    CHECK(climb_mm_s == 120);
    CHECK(climb_e8(climb_mm_s) == 1);
    CHECK(climb_e8(-climb_mm_s) == -1);
    CHECK(climb_e8(5000) == 40);
    CHECK(climb_e8(0) == 0);
}

TEST_CASE("atmosphere: an unusable window is refused, not guessed at") {
    int32_t climb_mm_s = 123;
    CHECK_FALSE(flight::climb_mm_s_from_altitude(1010000, 1000000, 0, climb_mm_s));
    CHECK_FALSE(flight::climb_mm_s_from_altitude(1010000, 1000000, 100, climb_mm_s));
    CHECK_FALSE(flight::climb_mm_s_from_altitude(1010000, 1000000, 60000, climb_mm_s));
    CHECK(climb_mm_s == 123);
}

TEST_CASE("atmosphere: an absurd rate saturates instead of overflowing int16") {
    int32_t climb_mm_s = 0;
    REQUIRE(flight::climb_mm_s_from_altitude(9000000, -500000, 500, climb_mm_s));
    CHECK(climb_e8(climb_mm_s) == 32767);
    REQUIRE(flight::climb_mm_s_from_altitude(-500000, 9000000, 500, climb_mm_s));
    CHECK(climb_e8(climb_mm_s) == -32768);
}

TEST_CASE("atmosphere: a real climb through the table reads back as its rate") {
    const uint32_t pressure_low_mpa = flight::altitude_mm_to_pressure_mpa(1000000);
    const uint32_t pressure_high_mpa = flight::altitude_mm_to_pressure_mpa(1010000);
    int32_t climb_mm_s = 0;
    REQUIRE(flight::climb_mm_s_from_altitude(flight::pressure_to_altitude_mm(pressure_high_mpa),
                                             flight::pressure_to_altitude_mm(pressure_low_mpa),
                                             2000, climb_mm_s));
    CHECK(climb_mm_s == doctest::Approx(5000).epsilon(0.005));
}

TEST_CASE("atmosphere: a pascal is centimetres of altitude, so the curve is walked finer") {
    const int32_t sea = flight::pressure_to_altitude_mm(flight::kIsaSeaLevelPa * 1000);
    CHECK(flight::pressure_to_altitude_mm((flight::kIsaSeaLevelPa - 1) * 1000) - sea == 84);
    CHECK(sea - flight::pressure_to_altitude_mm(flight::kIsaSeaLevelPa * 1000 + 1000) == 83);
}

TEST_CASE("atmosphere: a climb window waits for a height a window back, then slides with each") {
    flight::ClimbWindow window{1000};
    int32_t climb_mm_s = 0;
    for (uint32_t at_ms = 0; at_ms < 1000; at_ms += 250)
        CHECK_FALSE(window.observe(static_cast<int32_t>(at_ms) * 3, at_ms, climb_mm_s));
    for (uint32_t at_ms = 1000; at_ms <= 3000; at_ms += 250) {
        CAPTURE(at_ms);
        REQUIRE(window.observe(static_cast<int32_t>(at_ms) * 3, at_ms, climb_mm_s));
        CHECK(climb_mm_s == 3000);
    }
}

TEST_CASE("atmosphere: a climb window takes the height nearest a window back, then forgets") {
    flight::ClimbWindow window{1000};
    int32_t climb_mm_s = 0;
    for (const uint32_t at_ms : {0u, 245u, 510u, 755u, 990u}) window.observe(0, at_ms, climb_mm_s);
    constexpr int32_t kClimbedMm = 1250;
    constexpr int32_t kBackMs = 1250 - 245;
    REQUIRE(window.observe(kClimbedMm, 1250, climb_mm_s));
    CHECK(climb_mm_s == (kClimbedMm * 1000 + kBackMs / 2) / kBackMs);

    window.reset();
    CHECK_FALSE(window.observe(5000, 1500, climb_mm_s));
}
