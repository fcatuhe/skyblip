#include <initializer_list>
#include <vector>

#include "core/flight/state.h"
#include "core/model/ownship.h"
#include "core/timing/channel.h"
#include "core/timing/slot.h"
#include "core/timing/transmit.h"
#include "doctest/doctest.h"
#include "ports/rf.h"
#include "test/support/anchored_clock.h"
#include "test/support/fresh_fix.h"

using namespace skyblip;
using namespace skyblip::timing;

namespace {

Transmitter airborne_transmitter(uint32_t address = 0x5B7E57) {
    Transmitter transmitter;
    transmitter.configure(address);
    return transmitter;
}

SlotPlan slot_plan(int phase_ms) {
    Scheduler scheduler;
    return scheduler.plan(phase_ms, anchored());
}

int instant_at(uint32_t address, uint32_t utc_s) {
    const int phase = Transmitter::slot_in(utc_s) == 0 ? 500 : 900;
    return airborne_transmitter(address)
        .attempt(slot_plan(phase), utc_s, utc_s * 1000, true, kFixSolvedAtSecondEnd)
        .at_ms;
}

bool position_burst(const Transmitter::Attempt& attempt) {
    return attempt.go && attempt.payload == Transmitter::Payload::Position;
}

bool bursts_overlap(int one_ms, int other_ms) {
    const int apart = one_ms > other_ms ? one_ms - other_ms : other_ms - one_ms;
    return apart < static_cast<int>(Transmitter::kAirTimeMs);
}

}

TEST_CASE("transmit: a position on A goes out from 450 to 810 ms" * doctest::test_suite("main")) {
    Transmitter transmitter = airborne_transmitter();
    int earliest = 1000, latest = 0;
    for (uint32_t utc_s = 1000; utc_s < 6000; utc_s += 2) {
        const Transmitter::Attempt attempt =
            transmitter.attempt(slot_plan(500), utc_s, utc_s * 1000, true, kFixSolvedAtSecondEnd);
        REQUIRE(attempt.go);
        CHECK(attempt.frequency_hz == adsl::kMBand0Hz);
        if (attempt.at_ms < earliest) earliest = attempt.at_ms;
        if (attempt.at_ms > latest) latest = attempt.at_ms;
    }
    CHECK(earliest == 450);
    CHECK(latest == 810);
    CHECK(latest ==
          kWindowAMs.end_ms - static_cast<int>(Transmitter::kAirTimeMs) - kCompletionAllowanceMs);
}

TEST_CASE("transmit: a position on B goes out from 830 to 990 ms, where the direct slot ends" *
          doctest::test_suite("main")) {
    Transmitter transmitter = airborne_transmitter();
    int earliest = 2000, latest = 0;
    for (uint32_t utc_s = 1; utc_s < 5000; utc_s += 2) {
        const Transmitter::Attempt attempt =
            transmitter.attempt(slot_plan(900), utc_s, utc_s * 1000, true, kFixSolvedAtSecondEnd);
        REQUIRE(attempt.go);
        if (attempt.at_ms < earliest) earliest = attempt.at_ms;
        if (attempt.at_ms > latest) latest = attempt.at_ms;
    }
    CHECK(earliest == 830);
    CHECK(latest == 990);
    CHECK(latest ==
          adsl::kDirectEndMs - static_cast<int>(Transmitter::kAirTimeMs) - kCompletionAllowanceMs);
}

TEST_CASE("transmit: each burst type's first and last instants are its window's") {
    using Payload = Transmitter::Payload;
    CHECK(Transmitter::window_of(Payload::Status, 0).start_ms == 450);
    CHECK(Transmitter::last_instant(Payload::Status, 0) == 810);
    CHECK(Transmitter::window_of(Payload::Status, 1).start_ms == 830);
    CHECK(Transmitter::last_instant(Payload::Status, 1) == 990);
    CHECK(Transmitter::window_of(Payload::Callsign, 1).start_ms == 1000);
    CHECK(Transmitter::last_instant(Payload::Callsign, 1) == 1190);
}

TEST_CASE("transmit: a burst keys late only while its frame still ends inside its bounds") {
    using Payload = Transmitter::Payload;
    constexpr int kInstantToDoneUs = 5530;
    for (const Payload payload : {Payload::Position, Payload::Status}) {
        for (const int slot : {0, 1}) {
            const int last_key_ms = Transmitter::last_key(payload, slot, -1000);
            CHECK(last_key_ms > Transmitter::last_instant(payload, slot));
            CHECK(last_key_ms * 1000 + kInstantToDoneUs <= 1000000);
            CHECK(last_key_ms * 1000 + kInstantToDoneUs <=
                  Transmitter::window_of(payload, slot).end_ms * 1000);
        }
    }
    const int name_last_key_ms = Transmitter::last_key(Payload::Callsign, 1, 0);
    CHECK(name_last_key_ms > Transmitter::last_instant(Payload::Callsign, 1));
    CHECK(name_last_key_ms * 1000 + kInstantToDoneUs <= 1200000);
    const int fix_last_key_ms = Transmitter::last_key(Payload::Position, 0, 0);
    CHECK(fix_last_key_ms > Transmitter::kFixMaxAgeMs - Transmitter::kFixAgeAllowanceMs);
    CHECK(fix_last_key_ms * 1000 + kInstantToDoneUs <= 500000);
}

TEST_CASE("transmit: the channel check before a window's first instant listens on its channel") {
    CHECK(PoliteAccess::kCcaLeadUs == 2200);
    CHECK(PoliteAccess::kCcaLeadUs <= static_cast<uint32_t>(kSwitchLeadMs) * 1000);
}

TEST_CASE("transmit: two devices do not pick the same instant every second" *
          doctest::test_suite("main")) {
    Transmitter first = airborne_transmitter(0x5B7E57);
    Transmitter second = airborne_transmitter(0x123456);
    int same = 0;
    for (uint32_t utc_s = 0; utc_s < 100; utc_s += 2) {
        if (first.attempt(slot_plan(500), utc_s, utc_s * 1000, true, kFixSolvedAtSecondEnd).at_ms ==
            second.attempt(slot_plan(500), utc_s, utc_s * 1000, true, kFixSolvedAtSecondEnd).at_ms)
            same++;
    }
    CHECK(same < 5);
}

TEST_CASE("transmit: a shared instant in one second is a fresh draw in the next") {
    constexpr uint32_t kOwnAddress = 0x5B7E57;
    constexpr uint32_t kPeerAddress = 0x5B003B;
    CHECK(instant_at(kOwnAddress, 1) == instant_at(kPeerAddress, 1));
    CHECK(instant_at(kOwnAddress, 2) - instant_at(kPeerAddress, 2) == -182);

    const int shared_ms = instant_at(kOwnAddress, 1);
    const int own_next_ms = instant_at(kOwnAddress, 2);
    int shared = 0, still_overlapping = 0;
    for (uint32_t address = 0x5B0000; address < 0x5C0000; address++) {
        if (address == kOwnAddress || instant_at(address, 1) != shared_ms) continue;
        shared++;
        if (bursts_overlap(own_next_ms, instant_at(address, 2))) still_overlapping++;
    }
    REQUIRE(shared > 100);
    CHECK(still_overlapping * 10 < shared);
}

TEST_CASE("transmit: the burst completes inside the direct slot, tail or no tail") {
    Transmitter transmitter = airborne_transmitter();
    for (uint32_t utc_s = 1; utc_s < 400; utc_s += 2) {
        const Transmitter::Attempt attempt =
            transmitter.attempt(slot_plan(900), utc_s, utc_s * 1000, true, kFixSolvedAtSecondEnd);
        REQUIRE(attempt.go);
        CHECK(attempt.frequency_hz == adsl::kMBand1Hz);
        CHECK(attempt.at_ms >= kWindowBMs.start_ms);
        CHECK(attempt.at_ms + static_cast<int>(Transmitter::kAirTimeMs) + kCompletionAllowanceMs <=
              adsl::kDirectEndMs);
    }
    CHECK_FALSE(position_burst(
        transmitter.attempt(slot_plan(100), 500, 500000, true, kFixSolvedAtSecondEnd)));
}

TEST_CASE("transmit: consecutive transmissions alternate channel and slot") {
    Transmitter transmitter = airborne_transmitter();
    CHECK(
        transmitter.attempt(slot_plan(500), 10, 10000, true, kFixSolvedAtSecondEnd).frequency_hz ==
        adsl::kMBand0Hz);
    CHECK_FALSE(position_burst(
        transmitter.attempt(slot_plan(900), 10, 10000, true, kFixSolvedAtSecondEnd)));
    transmitter.sent(10, 10500);
    CHECK_FALSE(transmitter.attempt(slot_plan(500), 11, 11000, true, kFixSolvedAtSecondEnd).go);
    CHECK(
        transmitter.attempt(slot_plan(900), 11, 11000, true, kFixSolvedAtSecondEnd).frequency_hz ==
        adsl::kMBand1Hz);
}

TEST_CASE("transmit: a missed transmission does not put the channel out of step") {
    Transmitter transmitter = airborne_transmitter();
    CHECK(
        transmitter.attempt(slot_plan(500), 10, 10000, true, kFixSolvedAtSecondEnd).frequency_hz ==
        adsl::kMBand0Hz);
    CHECK(
        transmitter.attempt(slot_plan(500), 12, 12000, true, kFixSolvedAtSecondEnd).frequency_hz ==
        adsl::kMBand0Hz);
    CHECK(
        transmitter.attempt(slot_plan(900), 13, 13000, true, kFixSolvedAtSecondEnd).frequency_hz ==
        adsl::kMBand1Hz);
}

TEST_CASE("transmit: a solution is aged at the burst's instant, not at the top of its second" *
          doctest::test_suite("main")) {
    Transmitter transmitter = airborne_transmitter();
    const int at_ms =
        transmitter.attempt(slot_plan(500), 10, 10000, true, kFixSolvedAtSecondEnd).at_ms;
    const int32_t ceiling_ms = Transmitter::kFixMaxAgeMs - Transmitter::kFixAgeAllowanceMs;
    CHECK(transmitter.attempt(slot_plan(500), 10, 10000, true, ceiling_ms - at_ms).go);
    const Transmitter::Attempt late =
        transmitter.attempt(slot_plan(500), 10, 10000, true, ceiling_ms + 1 - at_ms);
    CHECK_FALSE(late.go);
    CHECK(late.stale);
    CHECK(late.at_ms == at_ms);

    CHECK(ceiling_ms + static_cast<int32_t>(Transmitter::kAirTimeMs) + kCompletionAllowanceMs ==
          Transmitter::kFixMaxAgeMs);

    CHECK(transmitter.attempt(slot_plan(500), 10, 10000, true, 250 - at_ms).go);

    CHECK_FALSE(transmitter.attempt(slot_plan(900), 11, 11000, true, 0).go);
}

TEST_CASE("transmit: nothing goes out unless the slot allows it") {
    Transmitter transmitter = airborne_transmitter();
    Scheduler scheduler;
    ClockState no_pps{true, false, 0};
    CHECK_FALSE(
        transmitter.attempt(scheduler.plan(500, no_pps), 10, 10000, true, kFixSolvedAtSecondEnd)
            .go);
    CHECK_FALSE(
        transmitter.attempt(scheduler.plan(300, anchored()), 10, 10000, true, kFixSolvedAtSecondEnd)
            .go);
    const Transmitter::Attempt early = transmitter.attempt(scheduler.plan(444, anchored()), 10,
                                                           10000, true, kFixSolvedAtSecondEnd);
    CHECK(early.go);
    CHECK(early.at_ms >= adsl::kDirectStartMs);
}

TEST_CASE("transmit: an exhausted hour blocks the burst and says so" *
          doctest::test_suite("main")) {
    Transmitter transmitter = airborne_transmitter();
    for (uint32_t i = 0; i < 7200; i++) transmitter.sent(i, i * 500);
    REQUIRE(transmitter.air_time().window_ms(3599500) == timing::AirTime::kBudgetMs);

    const Transmitter::Attempt attempt =
        transmitter.attempt(slot_plan(500), 7200, 3599500, true, kFixSolvedAtSecondEnd);
    CHECK_FALSE(attempt.go);
    CHECK(attempt.over_budget);
}

TEST_CASE("transmit: the design rate never reaches the limit, so nothing is ever blocked") {
    Transmitter transmitter = airborne_transmitter();
    for (uint32_t i = 0; i < 3600; i++) transmitter.sent(i, i * 1000);
    CHECK(transmitter.air_time().permille(3599000) == 5);
    const Transmitter::Attempt attempt =
        transmitter.attempt(slot_plan(500), 3600, 3600000, true, kFixSolvedAtSecondEnd);
    CHECK(attempt.go);
    CHECK_FALSE(attempt.over_budget);
}

namespace {
constexpr uint32_t kBeforeWrap = 0xFFFFFC00u;
}

TEST_CASE("transmit: the ground schedule is UTC's, so the millisecond wrap cannot move it") {
    Transmitter transmitter = airborne_transmitter();
    const uint32_t owned = transmitter.cycle_start();
    const int phase = Transmitter::slot_in(owned) == 0 ? 500 : 900;
    transmitter.sent(owned - 20, kBeforeWrap);
    constexpr Transmitter::Payload kPosition = Transmitter::Payload::Position;
    CHECK(
        transmitter.attempt(slot_plan(phase), owned, 1024u, false, kFixSolvedAtSecondEnd, kPosition)
            .go);
    CHECK_FALSE(
        transmitter
            .attempt(slot_plan(phase), owned + 1, 2024u, false, kFixSolvedAtSecondEnd, kPosition)
            .go);
}
