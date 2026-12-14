#include "core/timing/slot.h"
#include "doctest/doctest.h"
#include "test/support/half_second_feed.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

void dated_once_then_silent(Rig& rig) {
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.pps().set_locked(false);
    rig.run(0, 950);
    gnss::GnssSolution dated{};
    dated.utc_valid = true;
    dated.utc_s = kBaseUtcS;
    dated.sentences = ++rig.fix_updates;
    rig.product.bus().gnss.push(dated);
    rig.run(1000, 1950);
}

}

TEST_CASE("product: a silent receiver's UTC second counts on the uptime clock") {
    Rig rig;
    dated_once_then_silent(rig);
    REQUIRE(rig.state().clock.utc_s == 0);
    CHECK(rig.state().traffic_now_s(1950) == kBaseUtcS);

    rig.run(2000, 601000, 1000);
    CHECK(rig.state().own.utc_valid);
    CHECK(rig.state().traffic_now_s(601000) == kBaseUtcS + 600);
}

TEST_CASE("product: a silent receiver's UTC is withdrawn once the uptime clock may have drifted") {
    Rig rig;
    dated_once_then_silent(rig);
    const uint32_t last_ms = 1000 + timing::kUtcReferenceMaxAgeMs;
    rig.run(2000, last_ms, 1000);
    REQUIRE(rig.state().own.utc_valid);

    rig.run(last_ms + 1000, last_ms + 2000, 1000);
    CHECK_FALSE(rig.state().own.utc_valid);
    CHECK_FALSE(rig.state().clock.utc_valid);
    CHECK(rig.state().traffic_now_s(last_ms + 2000) == (last_ms + 2000) / 1000);

    gnss::GnssSolution dated{};
    dated.utc_valid = true;
    dated.utc_s = kBaseUtcS + 2002;
    dated.sentences = ++rig.fix_updates;
    rig.product.bus().gnss.push(dated);
    rig.run(last_ms + 3000, last_ms + 3000);
    CHECK(rig.state().own.utc_valid);
    CHECK(rig.state().traffic_now_s(last_ms + 3000) == kBaseUtcS + 2002);
}

TEST_CASE("product: a pulse back past the drift bound names its edge by the receiver's second") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    uint32_t updates = 0;
    for (uint32_t second = 1; second <= 3; second++)
        for (uint32_t half = 0; half < 2; half++) solve(rig, second, half, 0, updates);
    REQUIRE(rig.state().clock.utc_s == kBaseUtcS + 3);
    REQUIRE(rig.state().clock.utc_anchor_fixed);

    rig.platform.pps().set_locked(false);
    constexpr uint32_t kGapS = 2400;
    constexpr uint32_t kUptimeAheadMs = 1000;
    for (uint32_t gone_s = 400; gone_s <= kGapS; gone_s += 400) {
        const uint32_t ahead_ms = gone_s * kUptimeAheadMs / kGapS;
        deliver(rig, Solution{3 + gone_s, 0, 0, kFeedLatencyMs + ahead_ms, false}, updates);
    }
    REQUIRE(rig.state().own.utc_valid);

    rig.platform.pps().set_locked(true);
    constexpr uint32_t kBackS = 3 + kGapS + 2;
    for (uint32_t second = kBackS; second <= kBackS + 2; second++)
        for (uint32_t half = 0; half < 2; half++)
            deliver(rig, Solution{second, half * kHalfSecondFeedMs, 0, kFeedLatencyMs, true, -1},
                    updates);
    CHECK(rig.state().clock.utc_s == kBaseUtcS + kBackS + 1);
    CHECK(rig.state().own.fix_at_ms == (kBackS + 2) * 1000 + kHalfSecondFeedMs);
    CHECK(rig.state().own.fix_dated);
}
