#include <cmath>
#include <cstdint>

#include "core/flight/extrapolate.h"
#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/protocol/adsl.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::flight;
using namespace skyblip::protocol;

namespace {

constexpr double kMetresPer1e7 = 0.0011132 * 10;

model::Ownship flying(double latitude_deg, double longitude_deg, double speed_mps, double track_deg,
                      double climb_mps = 0.0, double turn_dps = 0.0) {
    model::Ownship own{};
    own.fix_valid = true;
    own.latitude_1e7 = static_cast<int32_t>(latitude_deg * 1e7);
    own.longitude_1e7 = static_cast<int32_t>(longitude_deg * 1e7);
    own.altitude_hae_mm = 1200000;
    own.altitude_msl_mm = 1155000;
    own.speed_mm_s = static_cast<int32_t>(speed_mps * 1000);
    own.track_cdeg = static_cast<int32_t>(track_deg * 100);
    own.climb_mm_s = static_cast<int32_t>(climb_mps * 1000);
    own.climb_valid = climb_mps != 0.0;
    own.turn_cdps = static_cast<int16_t>(turn_dps * 100);
    return own;
}

double north_m(int32_t from_latitude_1e7, int32_t to_latitude_1e7) {
    return (to_latitude_1e7 - from_latitude_1e7) * kMetresPer1e7;
}

double east_m(const model::Ownship& from, int32_t to_longitude_1e7) {
    const double cos_latitude = std::cos(from.latitude_1e7 / 1e7 * M_PI / 180.0);
    return (to_longitude_1e7 - from.longitude_1e7) * kMetresPer1e7 * cos_latitude;
}

}

TEST_CASE("extrapolate: a straight leg moves the fix along its own track") {
    const model::Ownship own = flying(48.5, 8.5, 40.0, 90.0);
    const Prediction at = extrapolate(own, 1000);
    REQUIRE(at.valid);
    CHECK(east_m(own, at.longitude_1e7) == doctest::Approx(40.0).epsilon(0.01));
    CHECK(north_m(own.latitude_1e7, at.latitude_1e7) == doctest::Approx(0.0).epsilon(0.01));
    CHECK(at.track_cdeg == own.track_cdeg);
    CHECK(at.altitude_hae_mm == own.altitude_hae_mm);

    CHECK(east_m(own, extrapolate(own, 500).longitude_1e7) == doctest::Approx(20.0).epsilon(0.02));
    CHECK(east_m(own, extrapolate(own, -1000).longitude_1e7) ==
          doctest::Approx(-40.0).epsilon(0.01));
    CHECK(extrapolate(own, 0).latitude_1e7 == own.latitude_1e7);
}

TEST_CASE("extrapolate: flying east across the antimeridian comes out at 180 west") {
    const model::Ownship own = flying(10.0, 179.9999, 60.0, 90.0);
    const Prediction at = extrapolate(own, 1000);
    REQUIRE(at.valid);
    CHECK(at.longitude_1e7 < -1799990000);
    CHECK(prediction_residual_m(at, own.latitude_1e7, own.longitude_1e7, own.altitude_hae_mm) ==
          doctest::Approx(60).epsilon(0.05));
}

TEST_CASE("extrapolate: a reported target moves along its reported track" *
          doctest::test_suite("main")) {
    const model::Ownship own = flying(48.5, 8.5, 40.0, 90.0);
    model::AircraftObservation observation{};
    observation.position_valid = true;
    observation.speed_valid = true;
    observation.latitude_1e7 = own.latitude_1e7;
    observation.longitude_1e7 = own.longitude_1e7;
    observation.altitude_m = 1200;
    observation.speed_q = 40 * 4;
    observation.track_c9 = 128;

    const Prediction at = extrapolate(observation, 1000);
    REQUIRE(at.valid);
    CHECK(east_m(own, at.longitude_1e7) == doctest::Approx(40.0).epsilon(0.01));
    CHECK(north_m(own.latitude_1e7, at.latitude_1e7) == doctest::Approx(0.0).epsilon(0.01));
    CHECK(at.altitude_hae_mm == observation.altitude_m * 1000);

    observation.climb_valid = true;
    observation.climb_e8 = 8 * 2;
    CHECK(extrapolate(observation, 1000).altitude_hae_mm == 1202000);

    observation.speed_valid = false;
    const Prediction still = extrapolate(observation, 1000);
    CHECK_FALSE(still.valid);
    CHECK(still.latitude_1e7 == observation.latitude_1e7);
    CHECK(still.longitude_1e7 == observation.longitude_1e7);
}

TEST_CASE("extrapolate: a circling glider is predicted on its arc, not on the tangent") {
    const model::Ownship own = flying(48.5, 8.5, 40.0, 0.0, 0.0, 20.0);
    const Prediction at = extrapolate(own, 1000);
    REQUIRE(at.valid);

    const double radius_m = 40.0 / (20.0 * M_PI / 180.0);
    const double arc_north = radius_m * std::sin(20.0 * M_PI / 180.0);
    const double arc_east = radius_m * (1.0 - std::cos(20.0 * M_PI / 180.0));
    CHECK(north_m(own.latitude_1e7, at.latitude_1e7) == doctest::Approx(arc_north).epsilon(0.02));
    CHECK(east_m(own, at.longitude_1e7) == doctest::Approx(arc_east).epsilon(0.05));

    model::Ownship straight = own;
    straight.turn_cdps = 0;
    CHECK(east_m(straight, extrapolate(straight, 1000).longitude_1e7) == doctest::Approx(0.0));

    CHECK(at.track_cdeg == doctest::Approx(2000).epsilon(0.01));
    model::Ownship left = flying(48.5, 8.5, 40.0, 0.0, 0.0, -20.0);
    CHECK(extrapolate(left, 1000).track_cdeg == doctest::Approx(34000).epsilon(0.01));
}

TEST_CASE("extrapolate: the climb carries both altitudes, and only when it is known") {
    const model::Ownship climbing = flying(48.5, 8.5, 30.0, 45.0, 2.0);
    const Prediction at = extrapolate(climbing, 1000);
    REQUIRE(at.valid);
    CHECK(at.altitude_hae_mm == climbing.altitude_hae_mm + 2000);
    CHECK(at.altitude_msl_mm == climbing.altitude_msl_mm + 2000);
    CHECK(extrapolate(climbing, -500).altitude_hae_mm == climbing.altitude_hae_mm - 1000);

    model::Ownship unknown = climbing;
    unknown.climb_valid = false;
    CHECK(extrapolate(unknown, 1000).altitude_hae_mm == unknown.altitude_hae_mm);
}

TEST_CASE("extrapolate: a gap longer than the bound is not predicted at all") {
    const model::Ownship own = flying(48.5, 8.5, 50.0, 90.0, 1.0);

    const Prediction inside = extrapolate(own, kExtrapolationCeilingMs);
    CHECK(inside.valid);
    CHECK(inside.longitude_1e7 != own.longitude_1e7);

    const Prediction outside = extrapolate(own, kExtrapolationCeilingMs + 1);
    CHECK_FALSE(outside.valid);
    CHECK(outside.latitude_1e7 == own.latitude_1e7);
    CHECK(outside.longitude_1e7 == own.longitude_1e7);
    CHECK(outside.altitude_hae_mm == own.altitude_hae_mm);
    CHECK(outside.track_cdeg == own.track_cdeg);

    CHECK_FALSE(extrapolate(own, -(kExtrapolationCeilingMs + 1)).valid);

    model::Ownship blind = own;
    blind.fix_valid = false;
    CHECK_FALSE(extrapolate(blind, 500).valid);
}

TEST_CASE("extrapolate: the residual is what the model missed, in metres") {
    const model::Ownship own = flying(48.5, 8.5, 40.0, 0.0, 2.0);
    const Prediction at = extrapolate(own, 1000);
    REQUIRE(at.valid);

    CHECK(prediction_residual_m(at, at.latitude_1e7, at.longitude_1e7, at.altitude_hae_mm) == 0);

    const int32_t five_north = at.latitude_1e7 + static_cast<int32_t>(5.0 / kMetresPer1e7);
    CHECK(prediction_residual_m(at, five_north, at.longitude_1e7, at.altitude_hae_mm + 3000) ==
          doctest::Approx(8).epsilon(0.2));

    const model::Ownship turning = flying(48.5, 8.5, 40.0, 0.0, 2.0, 25.0);
    const Prediction ignored_turn = extrapolate(own, 1000);
    const Prediction with_turn = extrapolate(turning, 1000);
    const uint32_t missed = prediction_residual_m(
        ignored_turn, with_turn.latitude_1e7, with_turn.longitude_1e7, with_turn.altitude_hae_mm);
    CHECK(missed > 5);
}

TEST_CASE("extrapolate: a target's height is GNSS against GNSS, else pressure against pressure") {
    model::Ownship own = flying(48.5, 8.5, 30.0, 0.0);
    own.pressure_altitude_mm = 1100000;
    own.pressure_altitude_valid = true;
    model::AircraftObservation target{};
    target.position_valid = true;
    target.latitude_1e7 = own.latitude_1e7;
    target.longitude_1e7 = own.longitude_1e7;
    target.altitude_m = 1500;
    target.altitude_valid = true;
    target.pressure_altitude_ft = 4000;
    target.pressure_altitude_valid = true;
    int32_t north = 0, east = 0, up = 0;
    bool up_valid = false;

    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK(up_valid);
    CHECK(up == 300);

    target.altitude_valid = false;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK(up_valid);
    CHECK(up == 119);

    own.pressure_altitude_valid = false;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK_FALSE(up_valid);
    CHECK(up == 0);

    own.pressure_altitude_valid = true;
    target.pressure_altitude_valid = false;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK_FALSE(up_valid);
    CHECK(up == 0);
}

TEST_CASE("extrapolate: a height known invalid apart from the fix compares no GNSS height") {
    model::Ownship own = flying(48.5, 8.5, 30.0, 0.0);
    own.altitude_hae_valid = false;
    model::AircraftObservation target{};
    target.position_valid = true;
    target.latitude_1e7 = own.latitude_1e7;
    target.longitude_1e7 = own.longitude_1e7;
    target.altitude_m = 1500;
    target.altitude_valid = true;
    int32_t up = 0;
    CHECK_FALSE(gnss_relative_altitude_m(own, target, up));

    int32_t north = 0, east = 0;
    bool up_valid = true;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK_FALSE(up_valid);

    own.altitude_hae_valid = true;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK(up_valid);
}

TEST_CASE("extrapolate: a relative height past int32 stops at the type's limit") {
    auto own = flying(48.1, 8.1, 0.0, 0.0);
    model::AircraftObservation target{};
    target.position_valid = true;
    target.altitude_valid = true;
    target.latitude_1e7 = own.latitude_1e7;
    target.longitude_1e7 = own.longitude_1e7;
    int32_t north, east, up;
    bool up_valid;

    target.altitude_m = INT32_MIN;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK(up == INT32_MIN);

    target.altitude_m = INT32_MAX;
    own.altitude_hae_mm = -1200000;
    REQUIRE(relative_north_east_up(own, target, north, east, up, up_valid));
    CHECK(up == INT32_MAX);
    CHECK(up_valid);
}

TEST_CASE("adsl: own Traffic is the solution as measured, named by its own quarter second" *
          doctest::test_suite("main")) {
    model::Ownship own{};
    own.fix_valid = true;
    own.latitude_1e7 = 485000000;
    own.longitude_1e7 = 85000000;
    own.altitude_hae_mm = 1200000;
    own.speed_mm_s = 50000;
    own.track_cdeg = 9000;
    own.climb_mm_s = 2000;
    own.climb_valid = true;
    own.vdop_e2 = 150;
    own.utc_s = 1000;

    adsl::Packet at_second{};
    from_own(at_second, own, 0xABCDEF, 6, 4);
    CHECK(int(at_second.timestamp) == 40);

    own.utc_ms = 500;
    adsl::Packet at_half{};
    from_own(at_half, own, 0xABCDEF, 6, 4);
    CHECK(int(at_half.timestamp) == 42);
    CHECK(at_half.altitude_m() == at_second.altitude_m());
    CHECK(at_half.latitude_1e7() == at_second.latitude_1e7());
    CHECK(at_half.longitude_1e7() == at_second.longitude_1e7());
}

TEST_CASE("adsl: the timestamp is quarter seconds inside a fifteen second cycle") {
    CHECK(int(adsl::timestamp_code(0, 0)) == 0);
    CHECK(int(adsl::timestamp_code(14, 0)) == 56);
    CHECK(int(adsl::timestamp_code(15, 0)) == 0);
    CHECK(int(adsl::timestamp_code(14, 999)) == 59);
    CHECK(int(adsl::timestamp_code(14, 1000)) == 0);
    CHECK(int(adsl::timestamp_code(0, -250)) == 59);
    for (uint32_t utc_s = 0; utc_s < 60; utc_s++)
        for (int32_t lead = -1000; lead <= 1000; lead += 125)
            CHECK(int(adsl::timestamp_code(utc_s, lead)) < 60);
}
