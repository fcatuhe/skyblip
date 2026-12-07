#include "core/timing/durable_write.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::timing;

namespace {

SlotPlan anchored_plan(int phase_ms) {
    ClockState clock{};
    clock.utc_valid = true;
    clock.pps_locked = true;
    Scheduler scheduler{};
    return scheduler.plan(phase_ms, clock);
}

SlotPlan holdover_plan(int phase_ms) {
    ClockState clock{};
    clock.utc_valid = true;
    clock.pps_locked = false;
    clock.since_edge_ms = 10000;
    clock.pps_edge_us = 12'000'000;
    Scheduler scheduler{};
    return scheduler.plan(phase_ms, clock);
}

bool free_at(int phase_ms) {
    return DurableWriteWindow::free_at(anchored_plan(phase_ms), phase_ms,
                                       DurableWriteWindow::kWorstWriteMs);
}

bool free_in_holdover_at(int phase_ms) {
    return DurableWriteWindow::free_at(holdover_plan(phase_ms), phase_ms,
                                       DurableWriteWindow::kWorstWriteMs);
}

DwellPhase view_at(int phase_ms, uint32_t at_ms) {
    DwellPhase dwell{};
    dwell.armed = true;
    dwell.phase_ms = phase_ms;
    dwell.at_ms = at_ms;
    return dwell;
}

}

TEST_CASE("durable write: the cost is the nRF52840's own page erase plus the copy") {
    CHECK(DurableWriteWindow::kPageEraseMs == 85);
    CHECK(DurableWriteWindow::kWordWriteUs == 41);
    CHECK(DurableWriteWindow::kWorstWriteMs == 93);
    CHECK(DurableWriteWindow::kPartialEraseMs < static_cast<uint32_t>(kSwitchRetuneMs));
}

TEST_CASE("durable write: the free phase is the one the dwell map leaves") {
    int first_free = -1;
    int last_free = -1;
    int stretches = 0;
    bool was_free = false;
    for (int phase = 0; phase < 1000; phase++) {
        const bool free = free_at(phase);
        if (free && !was_free) {
            stretches++;
            if (first_free < 0) first_free = phase;
        }
        if (free) last_free = phase;
        was_free = free;
    }
    CHECK(stretches == 1);
    CHECK(first_free == 207);
    CHECK(last_free == 344);

    CHECK_FALSE(free_at(0));
    CHECK_FALSE(free_at(109));
    CHECK(free_at(207));
    CHECK(free_at(344));
    CHECK_FALSE(free_at(345));
}

TEST_CASE("durable write: the retune guards between dwells are not free time") {
    const Window uplink = dwell_of(kUplinkWindowMs);
    for (int phase = kWindowBSpillMs; phase < uplink.start_ms; phase++) CHECK_FALSE(free_at(phase));
    for (int phase = uplink.end_ms; phase < dwell_of(kWindowAMs).start_ms; phase++)
        CHECK_FALSE(free_at(phase));
}

TEST_CASE("durable write: slot 0's head is refused because the direct slot follows it") {
    for (int phase = dwell_of(kWindowAMs).start_ms; phase < adsl::kDirectStartMs; phase++)
        CHECK_FALSE(free_at(phase));
    for (int phase = adsl::kDirectStartMs; phase < 1000; phase++) CHECK_FALSE(free_at(phase));
}

TEST_CASE("durable write: a write is never allowed to span the top of the second") {
    CHECK(free_in_holdover_at(dwell_of(kWindowBMs).start_ms));
    CHECK(free_in_holdover_at(902));
    for (int phase = 903; phase < 1000; phase++) CHECK_FALSE(free_in_holdover_at(phase));
}

TEST_CASE("durable write: nothing pending is not a decision to make") {
    DurableWriteWindow window;
    CHECK(window.decide(anchored_plan(250), view_at(250, 0), 0) == DurableWriteVerdict::Idle);
    CHECK(window.writes() == 0);
}

TEST_CASE("durable write: rapid changes coalesce into one placement") {
    DurableWriteWindow window;
    uint32_t now_ms = 10000;
    for (int i = 0; i < 6; i++) {
        window.request(now_ms);
        now_ms += 150;
        CHECK(window.decide(anchored_plan(250), view_at(250, now_ms), now_ms) ==
              DurableWriteVerdict::Hold);
    }
    CHECK(window.requests() == 6);

    now_ms += DurableWriteWindow::kSettleMs;
    REQUIRE(window.decide(anchored_plan(250), view_at(250, now_ms), now_ms) ==
            DurableWriteVerdict::Place);
    window.placed(now_ms, false);
    CHECK(window.writes() == 1);
    CHECK(window.forced() == 0);
    CHECK_FALSE(window.pending());
}

TEST_CASE("durable write: a burst in flight refuses the write whatever the phase") {
    DurableWriteWindow window;
    window.request(0);
    const uint32_t now_ms = DurableWriteWindow::kSettleMs;
    DwellPhase dwell = view_at(250, now_ms);
    dwell.burst_armed = true;
    CHECK(window.decide(anchored_plan(250), dwell, now_ms) == DurableWriteVerdict::Hold);
    dwell.burst_armed = false;
    CHECK(window.decide(anchored_plan(250), dwell, now_ms) == DurableWriteVerdict::Place);
}

TEST_CASE("durable write: a stale view of the second refuses rather than guesses") {
    DurableWriteWindow window;
    window.request(0);
    const uint32_t now_ms = DurableWriteWindow::kSettleMs;
    const DwellPhase stale = view_at(250, now_ms - DurableWriteWindow::kViewStaleMs - 1);
    CHECK(window.decide(anchored_plan(250), stale, now_ms) == DurableWriteVerdict::Hold);
    CHECK(window.decide(anchored_plan(250), view_at(250, now_ms), now_ms) ==
          DurableWriteVerdict::Place);
}

TEST_CASE("durable write: with no dwell armed there is nothing to wait for") {
    DurableWriteWindow window;
    window.request(0);
    DwellPhase dwell{};
    dwell.armed = false;
    const uint32_t now_ms = DurableWriteWindow::kSettleMs;
    CHECK(window.decide(anchored_plan(500), dwell, now_ms) == DurableWriteVerdict::Place);
}

TEST_CASE("durable write: the bound outranks the coalescing settle") {
    DurableWriteWindow window;
    uint32_t now_ms = 0;
    window.request(now_ms);
    while (now_ms < DurableWriteWindow::kDeferCeilingMs) {
        now_ms += 100;
        window.request(now_ms);
        if (now_ms < DurableWriteWindow::kDeferCeilingMs)
            CHECK(window.decide(anchored_plan(500), view_at(500, now_ms), now_ms) ==
                  DurableWriteVerdict::Hold);
    }
    REQUIRE(window.decide(anchored_plan(500), view_at(500, now_ms), now_ms) ==
            DurableWriteVerdict::Forced);
    window.placed(now_ms, true);
    CHECK(window.writes() == 1);
    CHECK(window.forced() == 1);
    CHECK(window.worst_wait_ms() >= DurableWriteWindow::kDeferCeilingMs);
}

TEST_CASE("durable write: past the bound a free phase is still preferred") {
    DurableWriteWindow window;
    window.request(0);
    const uint32_t now_ms = DurableWriteWindow::kDeferCeilingMs;
    REQUIRE(window.decide(anchored_plan(500), view_at(500, now_ms), now_ms) ==
            DurableWriteVerdict::Forced);
    CHECK(window.decide(anchored_plan(250), view_at(250, now_ms), now_ms) ==
          DurableWriteVerdict::Place);
}

TEST_CASE("durable write: a change at any phase of the second is placed within the bound") {
    for (int start = 0; start < 1000; start += 5) {
        DurableWriteWindow window;
        const uint32_t requested_ms = static_cast<uint32_t>(60000 + start);
        window.request(requested_ms);
        uint32_t now_ms = requested_ms;
        bool placed = false;
        for (int step = 0; step < 400 && !placed; step++) {
            now_ms += 10;
            const int phase = static_cast<int>(now_ms % 1000);
            const DurableWriteVerdict verdict =
                window.decide(anchored_plan(phase), view_at(phase, now_ms), now_ms);
            if (verdict == DurableWriteVerdict::Place) {
                window.placed(now_ms, false);
                placed = true;
            }
            REQUIRE(verdict != DurableWriteVerdict::Forced);
        }
        REQUIRE(placed);
        CHECK(window.worst_wait_ms() < DurableWriteWindow::kDeferCeilingMs);
        CHECK(window.worst_wait_ms() >= DurableWriteWindow::kSettleMs);
        CHECK(window.worst_wait_ms() <= DurableWriteWindow::kSettleMs + 1000);
    }
}

TEST_CASE("durable write: the settle, the bound and the stale view span the 49.7-day wrap") {
    const uint32_t before = 0xFFFFFF00u;

    DurableWriteWindow window;
    window.request(before);
    CHECK(window.decide(anchored_plan(250), view_at(250, before + 100u), before + 100u) ==
          DurableWriteVerdict::Hold);
    const uint32_t settled = before + DurableWriteWindow::kSettleMs;
    REQUIRE(settled < before);
    CHECK(window.decide(anchored_plan(250), view_at(250, settled), settled) ==
          DurableWriteVerdict::Place);
    window.placed(settled, false);
    CHECK(window.worst_wait_ms() == DurableWriteWindow::kSettleMs);

    DurableWriteWindow bound;
    bound.request(before);
    const uint32_t spent = before + DurableWriteWindow::kDeferCeilingMs;
    CHECK(bound.decide(anchored_plan(500), view_at(500, spent), spent) ==
          DurableWriteVerdict::Forced);

    DurableWriteWindow view;
    const uint32_t asked = 20u;
    view.request(asked - 800u);
    const DwellPhase fresh = view_at(210, 0xFFFFFFC0u);
    const DwellPhase stale = view_at(210, 0xFFFFFF00u);
    CHECK(view.decide(anchored_plan(210), fresh, asked) == DurableWriteVerdict::Place);
    CHECK(view.decide(anchored_plan(210), stale, asked) == DurableWriteVerdict::Hold);
}
