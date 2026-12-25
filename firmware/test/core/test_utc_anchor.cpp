#include "core/gnss/utc_anchor.h"
#include "core/timing/slot.h"
#include "doctest/doctest.h"
#include "test/support/timed_fix.h"

using namespace skyblip;

TEST_CASE("utc anchor: one unmarked late solution does not move the anchored second" *
          doctest::test_suite("main")) {
    timing::ClockState clock{};
    gnss::UtcAnchor anchor{};
    const auto step = [&](uint32_t edge_s, uint32_t utc_offset_s, bool relabeled = false) {
        clock.pps_locked = true;
        timing::take_edge(clock, uint64_t{edge_s} * 1000000, uint64_t{edge_s} * 1000000 + 100000);
        gnss::GnssSolution solution =
            timed_fix({.utc_offset_s = utc_offset_s, .sentences = edge_s});
        solution.relabeled = relabeled;
        const uint32_t now_ms = edge_s * 1000 + 100;
        const gnss::DatedSolution dated = gnss::UtcAnchor::date(solution, now_ms, clock);
        anchor.observe(solution, dated.at_ms, now_ms, 50, clock);
    };

    step(10, 0);
    CHECK(clock.utc_s == kBaseUtcS);
    CHECK(clock.utc_anchor_fixed);

    step(11, 0);
    CHECK(clock.utc_s == kBaseUtcS + 1);

    step(12, 2);
    CHECK(clock.utc_s == kBaseUtcS + 2);

    step(13, 2, true);
    CHECK(clock.utc_s == kBaseUtcS + 3);
    step(14, 3, true);
    CHECK(clock.utc_s == kBaseUtcS + 3);
}
