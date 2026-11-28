#include <cstdlib>
#include <string>

#include "boards/common/producer.h"
#include "core/annunciation/annunciator.h"
#include "core/events/link.h"
#include "core/flight/atmosphere.h"
#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/protocol/adsl.h"
#include "doctest/doctest.h"
#include "test/support/product_rig.h"

using namespace skyblip;

TEST_CASE("product: barometric pressure drives vertical speed" * doctest::test_suite("main")) {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(rig.product.ownship().barometer_active());

    rig.push_barometer(100000, 1000);
    rig.run(1000, 1000);
    CHECK(rig.product.ownship().barometer_active());
    rig.push_barometer(101000, 3000);
    rig.run(3000, 3000);

    CHECK(rig.state().own.climb_mm_s == doctest::Approx(5000).epsilon(0.05));
}

TEST_CASE("product: a baro sample inside the window is ignored, not extrapolated") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_barometer(100000, 1000);
    rig.run(1000, 1000);
    rig.push_barometer(199000, 1100);
    rig.run(1100, 1100);
    CHECK(rig.state().own.climb_mm_s == 0);
}

TEST_CASE("product: with no barometer, vertical speed comes from GNSS") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);

    rig.push_fix(1000, 1);
    rig.run(1000, 1000);
    rig.push_fix(1010, 2);
    rig.run(3000, 3000);

    CHECK_FALSE(rig.product.ownship().barometer_active());
    CHECK(rig.state().own.climb_mm_s == doctest::Approx(5000).epsilon(0.05));
}

TEST_CASE("product: once the barometer speaks, GNSS stops setting vertical speed") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);

    rig.push_barometer(100000, 500);
    rig.run(500, 500);
    rig.push_barometer(100200, 1500);
    rig.run(1500, 1500);
    const int32_t from_barometer = rig.state().own.climb_mm_s;
    CHECK(from_barometer == doctest::Approx(2000).epsilon(0.1));

    rig.push_fix(1000, 1);
    rig.run(2000, 2000);
    rig.push_fix(1200, 2);
    rig.run(4000, 4000);

    CHECK(rig.state().own.climb_mm_s == from_barometer);
}

TEST_CASE("product: a barometer that stops answering hands vertical speed back to GNSS") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_barometer(100000, 500);
    rig.run(500, 500);
    rig.push_barometer(100200, 1500);
    rig.run(1500, 1500);
    REQUIRE(rig.product.ownship().barometer_active());

    rig.push_fix(1000, 1);
    rig.run(6000, 6000);
    rig.push_fix(1010, 2);
    rig.run(8000, 8000);

    CHECK_FALSE(rig.product.ownship().barometer_active());
    CHECK(rig.state().own.climb_valid);
    CHECK(rig.state().own.climb_mm_s == doctest::Approx(5000).epsilon(0.05));
}

TEST_CASE("product: a climb is dated by its newest height, the conversion or the solution") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_barometer(100000, 500);
    rig.run(520, 520);
    rig.push_barometer(100200, 1500);
    rig.run(1540, 1540);
    CHECK(rig.state().own.climb_at_ms == 1500);

    rig.push_fix(1000, 1);
    rig.run(6000, 6000);
    rig.push_fix(1010, 2);
    rig.run(8000, 8000);
    REQUIRE_FALSE(rig.product.ownship().barometer_active());
    CHECK(rig.state().own.climb_valid);
    CHECK(rig.state().own.climb_at_ms == rig.state().own.fix_at_ms);
}

TEST_CASE("product: a climb no source has renewed for three seconds is withdrawn") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_barometer(100000, 500);
    rig.run(500, 500);
    rig.push_barometer(100200, 1500);
    rig.run(1500, 4500);
    CHECK(rig.state().own.climb_valid);
    rig.run(4550, 4600);
    CHECK_FALSE(rig.state().own.climb_valid);
}

TEST_CASE("product: with neither a fix nor a barometer the climb is not valid") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(1000, 1);
    rig.run(1000, 1000);
    rig.push_fix(1010, 2);
    rig.run(3000, 3000);
    REQUIRE(rig.state().own.climb_valid);

    rig.product.bus().gnss.push(gnss::GnssSolution{});
    rig.run(4000, 4000);
    CHECK_FALSE(rig.state().own.climb_valid);
}

TEST_CASE("product: a 2D fix goes on air with its climb marked unavailable (ADS-L G.1.9)" *
          doctest::test_suite("main")) {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(1000, 1);
    rig.run(1000, 1000);
    rig.push_fix(1010, 2);
    rig.run(3000, 3000);
    REQUIRE(rig.state().own.climb_valid);

    rig.push_2d_fix(1010, 3);
    rig.run(4000, 4000);
    CHECK(rig.state().own.fix_valid);
    CHECK_FALSE(rig.state().own.climb_valid);
    adsl::Packet burst{};
    protocol::from_own(burst, rig.state().own, rig.state().activation.address(), 6, 4);
    CHECK_FALSE(burst.has_climb());
}

TEST_CASE("product: own height is valid only while the receiver solves for it") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_fix(1000, 1);
    rig.run(1000, 1000);
    CHECK(rig.state().own.altitude_hae_valid);

    rig.push_2d_fix(1010, 2);
    rig.run(2000, 2000);
    CHECK(rig.state().own.fix_valid);
    CHECK_FALSE(rig.state().own.altitude_hae_valid);
}

TEST_CASE("product: the glass reads the climb damped, the air reads it as measured") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    rig.push_barometer(0, 500);
    rig.run(500, 500);
    rig.push_barometer(0, 1500);
    rig.run(1500, 1500);
    REQUIRE(rig.state().indicated.climb_mm_s == 0);

    rig.push_barometer(300, 2500);
    rig.run(2500, 2500);

    CHECK(rig.state().own.climb_mm_s == doctest::Approx(3000).epsilon(0.02));
    CHECK(rig.state().indicated.climb_mm_s == doctest::Approx(1000).epsilon(0.02));
    adsl::Packet burst{};
    protocol::from_own(burst, rig.state().own, rig.state().activation.address(), 6, 4);
    CHECK(burst.climb_e8() == 24);
}

namespace {

void push_moving_fix(Rig& rig, int32_t speed_mm_s, int32_t track_cdeg, uint32_t updates) {
    gnss::GnssSolution solution{};
    solution.fix_valid = true;
    solution.altitude_hae_mm = 1000000;
    solution.vdop_e2 = 150;
    solution.hdop_e2 = 100;
    solution.speed_mm_s = speed_mm_s;
    solution.track_cdeg = track_cdeg;
    solution.speed_valid = true;
    solution.track_valid = true;
    solution.sentences = updates;
    rig.product.bus().gnss.push(solution);
}

}

TEST_CASE("product: a stopped aircraft is not turning, whatever track the receiver reports") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    constexpr int32_t kStandstillMmS = 200;
    int32_t widest = 0;
    for (uint32_t i = 1; i <= 10; i++) {
        push_moving_fix(rig, kStandstillMmS, static_cast<int32_t>(i % 3) * 4000, i);
        rig.run(i * 1000, i * 1000);
        const int32_t turn = std::abs(rig.state().own.turn_cdps);
        if (turn > widest) widest = turn;
    }
    CHECK(widest == 0);
    CHECK(rig.state().indicated.turn_cdps == 0);
}

TEST_CASE("product: rolling again, the turn is measured from the first fix that rolled") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    push_moving_fix(rig, 200, 27000, 1);
    rig.run(1000, 1000);
    push_moving_fix(rig, 5000, 9000, 2);
    rig.run(2000, 2000);
    CHECK(rig.state().own.turn_cdps == 0);
    push_moving_fix(rig, 5000, 9300, 3);
    rig.run(3000, 3000);
    CHECK(rig.state().own.turn_cdps == 300);
}

TEST_CASE("product: the height a 3D fix returns with after a 2D spell is not a climb") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    uint32_t updates = 0;
    int32_t steepest_mm_s = 0;
    const auto apply_at = [&](uint32_t now_ms) {
        rig.run(now_ms, now_ms);
        const model::Ownship& own = rig.state().own;
        if (own.climb_valid && std::abs(own.climb_mm_s) > steepest_mm_s)
            steepest_mm_s = std::abs(own.climb_mm_s);
    };

    uint32_t now_ms = 1000;
    for (; now_ms <= 3000; now_ms += 1000) {
        rig.push_fix(1000, ++updates);
        apply_at(now_ms);
    }
    for (; now_ms <= 6000; now_ms += 1000) {
        rig.push_2d_fix(1000, ++updates);
        apply_at(now_ms);
    }
    for (; now_ms <= 12000; now_ms += 1000) {
        rig.push_fix(1100, ++updates);
        apply_at(now_ms);
    }

    CHECK(steepest_mm_s == 0);
    CHECK(rig.state().own.climb_valid);
}

TEST_CASE("product: the PPS edge on the bus is the edge itself, to the microsecond") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);

    rig.platform.clock().set_microseconds(12345678);
    rig.product.run_pass(12345);
    CHECK(rig.state().clock.pps_locked);
    CHECK(rig.state().clock.pps_edge_us == 12000000u);
    CHECK(rig.state().clock.since_edge_ms == 345u);

    const uint64_t rebuilt =
        12345678u - static_cast<uint64_t>(rig.state().clock.since_edge_ms) * 1000;
    CHECK(rebuilt - rig.state().clock.pps_edge_us == 678u);

    rig.platform.pps().set_locked(false);
    rig.platform.clock().set_microseconds(15345678);
    rig.product.run_pass(15345);
    CHECK_FALSE(rig.state().clock.pps_locked);
    CHECK(rig.state().clock.pps_edge_us == 12000000u);
    CHECK(rig.state().clock.since_edge_ms == 3345u);
}

TEST_CASE("product: the first fix is announced once, then own-ship settles before it flies") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 500);
    CHECK_FALSE(rig.product.ownship().first_fix().ever_fixed());
    CHECK_FALSE(rig.platform.annunciator().sounding());

    rig.push_fix(1000, 1);
    uint16_t first_note_hz = 0;
    for (uint32_t now_ms = 550; now_ms <= 700; now_ms += 10) {
        rig.platform.clock().set_milliseconds(now_ms);
        rig.product.run_pass(now_ms);
        if (first_note_hz == 0) first_note_hz = rig.platform.annunciator().pitch_hz();
    }
    CHECK(rig.product.ownship().first_fix().ever_fixed());
    CHECK(first_note_hz == annunciation::kFirstFixJingle[0].pitch_hz);
    CHECK(rig.platform.annunciator().motor_starts() == 0);

    rig.run(750, 3000);
    CHECK_FALSE(rig.platform.annunciator().sounding());

    const gnss::FirstFix& fix = rig.product.ownship().first_fix();
    CHECK_FALSE(fix.settled(3000));
    CHECK_FALSE(fix.settled(fix.fix_since_ms() + gnss::kFirstFixSettleMs - 1));
    CHECK(fix.settled(fix.fix_since_ms() + gnss::kFirstFixSettleMs));

    gnss::GnssSolution lost{};
    lost.fix_valid = false;
    rig.product.bus().gnss.push(lost);
    rig.run(3050, 3200);
    CHECK_FALSE(fix.settled(3200));
    rig.push_fix(1000, 2);
    rig.run(3250, 3400);
    CHECK_FALSE(rig.platform.annunciator().sounding());
    CHECK(fix.settled(fix.fix_since_ms() + gnss::kRefixSettleMs));
}

TEST_CASE("product: vertical speed is measured across the 49.7-day wrap") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    const uint32_t before_ms = 0u - 500u;
    const auto sample = [&](int32_t altitude_cm, uint32_t at_ms) {
        rig.push_barometer(altitude_cm, at_ms);
        rig.now_ms = at_ms;
        rig.run_span(0);
    };

    sample(100000, before_ms);
    CHECK(rig.product.ownship().barometer_active());
    sample(101000, before_ms + 1000u);
    CHECK(rig.state().own.climb_mm_s == doctest::Approx(10000).epsilon(0.01));
    sample(101500, before_ms + 1250u);
    CHECK(rig.state().own.climb_mm_s == doctest::Approx(12000).epsilon(0.01));
}

TEST_CASE("product: the free-running dwell phase steps forward through the 49.7-day wrap") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    uint64_t now_us = static_cast<uint64_t>(0xFFFFFF00u) * 1000u;

    rig.platform.pps().set_locked(false);
    rig.run_span_from_us(now_us, 0);
    REQUIRE_FALSE(rig.state().clock.pps_locked);

    int previous = rig.state().rf.dwell.phase_ms;
    bool wrapped = false;
    for (int step = 0; step < 20; step++) {
        const uint32_t before_ms = rig.platform.clock().milliseconds();
        rig.run_span_from_us(now_us, 0);
        if (rig.platform.clock().milliseconds() < before_ms) wrapped = true;
        CHECK(rig.state().rf.dwell.phase_ms == (previous + 50) % 1000);
        previous = rig.state().rf.dwell.phase_ms;
    }
    CHECK(wrapped);
}

TEST_CASE("product: with no fix the bus says how far the receiver has got") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);

    rig.run(0, 100);
    CHECK(rig.state().gnss.stage == gnss::Stage::Silent);

    gnss::GnssSolution looking{};
    rig.product.bus().gnss.push(looking);
    rig.run(150, 200);
    CHECK(rig.state().gnss.stage == gnss::Stage::Blind);

    gnss::GnssSolution dated{};
    dated.utc_valid = true;
    dated.utc_s = kBaseUtcS;
    rig.product.bus().gnss.push(dated);
    rig.run(250, 300);
    CHECK(rig.state().gnss.stage == gnss::Stage::Solving);
    CHECK(rig.state().gnss.stage_s == 0u);

    rig.push_timed_fix(0, 500);
    rig.run(350, 400);
    CHECK(rig.state().gnss.stage == gnss::Stage::Fixed);

    rig.run(450, 450 + gnss::kSentenceMaxAgeMs);
    CHECK(rig.state().gnss.stage == gnss::Stage::Silent);
}

TEST_CASE("product: a receiver restating its last fixed second does not wind the clock back") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 1000;
    rig.seconds(3, 0, 500);
    const uint32_t anchored = rig.state().clock.utc_s;
    REQUIRE(anchored == kBaseUtcS + 2);

    gnss::GnssSolution solving{};
    solving.utc_valid = true;
    solving.utc_s = anchored;
    solving.sentences = ++rig.fix_updates;
    rig.product.bus().gnss.push(solving);
    rig.run(rig.now_ms, rig.now_ms + 950);

    CHECK(rig.state().clock.utc_s == anchored + 1);
}

TEST_CASE("product: before any fix, the first dated sentence anchors the clock") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 950);

    gnss::GnssSolution dated{};
    dated.utc_valid = true;
    dated.utc_s = kBaseUtcS;
    dated.sentences = ++rig.fix_updates;
    rig.product.bus().gnss.push(dated);
    rig.run(1000, 1950);

    CHECK(rig.state().clock.utc_s == kBaseUtcS);
}

TEST_CASE("product: the BME280 publishes own pressure altitude, dated, and a silent one expires") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 3000);
    const model::Ownship& own = rig.state().own;
    REQUIRE(rig.product.ownship().barometer_active());
    CHECK(own.pressure_altitude_valid);
    CHECK(own.pressure_altitude_mm ==
          flight::pressure_to_altitude_mm(rig.state().barometer.pressure_mpa));
    CHECK(own.pressure_altitude_at_ms <= 3000);
    CHECK(own.pressure_altitude_at_ms + boards::kBarometerPublishPeriodMs + 50 > 3000);

    rig.platform.barometer().fitted = false;
    rig.run(3050, 3000 + 2 * boards::kBarometerPublishPeriodMs);
    CHECK(own.pressure_altitude_valid);
    rig.run(5050, 3000 + 4 * boards::kBarometerPublishPeriodMs + 100);
    CHECK_FALSE(rig.product.ownship().barometer_active());
    CHECK_FALSE(own.pressure_altitude_valid);
}

TEST_CASE("product: own pressure altitude is the sample's, at the instant it was measured") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(rig.state().own.pressure_altitude_valid);
    rig.push_barometer(152400, 900);
    rig.run(1000, 1000);
    CHECK(rig.state().own.pressure_altitude_valid);
    CHECK(rig.state().own.pressure_altitude_at_ms == 900);
    CHECK(rig.state().own.pressure_altitude_mm == doctest::Approx(1524000).epsilon(0.001));
}
