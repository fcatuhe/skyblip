#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/traffic/alarm.h"
#include "core/traffic/formation.h"
#include "core/traffic/lease.h"
#include "core/traffic/table.h"
#include "doctest/doctest.h"
#include "test/support/traffic_scene.h"

using namespace skyblip;
using namespace skyblip::traffic;

TEST_CASE("traffic: insert, find, count") {
    TrafficTable table;
    CHECK(table.count() == 0);
    int i = table.update(observation(0x111, 6, 100), 100);
    CHECK(i >= 0);
    CHECK(table.count() == 1);
    CHECK(table.find(6, 0x111) == i);
    CHECK(table.find(6, 0x222) == -1);
}

TEST_CASE("traffic: dedup merges the same target, fresher and direct win") {
    TrafficTable table;
    table.update(observation(0x111, 6, 100, model::Source::AdslUplink), 100);
    table.update(observation(0x111, 6, 100, model::Source::AdslDirect), 100);
    CHECK(table.count() == 1);
    int index = table.find(6, 0x111);
    CHECK(table.at(index)->observation.source == model::Source::AdslDirect);
    table.update(observation(0x111, 6, 90, model::Source::AdslUplink), 100);
    CHECK(table.at(index)->observation.received.at_s == 100);
}

TEST_CASE("traffic: a relay does not displace a direct reception that is still fresh") {
    TrafficTable table;
    table.update(observation(0x111, 6, 100, model::Source::AdslDirect), 100);
    const int index = table.find(6, 0x111);
    REQUIRE(index >= 0);

    const uint32_t hold_s = direct_preferred_max_age_s(observation(0x111, 6, 100));
    for (uint32_t later = 101; later <= 100 + hold_s; later++) {
        table.update(observation(0x111, 6, later, model::Source::AdslUplink), later);
        CHECK(table.count() == 1);
        CHECK(table.at(index)->observation.source == model::Source::AdslDirect);
        CHECK(table.at(index)->observation.received.at_s == 100);
    }

    const uint32_t past = 100 + hold_s + 1;
    table.update(observation(0x111, 6, past, model::Source::AdslUplink), past);
    CHECK(table.count() == 1);
    CHECK(table.at(index)->observation.source == model::Source::AdslUplink);
    CHECK(table.at(index)->observation.received.at_s == past);

    table.update(observation(0x222, 6, past, model::Source::AdslUplink), past);
    CHECK(table.count() == 2);
    table.update(observation(0x111, 6, past, model::Source::AdslDirect), past);
    CHECK(table.at(index)->observation.source == model::Source::AdslDirect);
}

TEST_CASE("traffic: the direct hold is the alarm layer's patience with a target") {
    CHECK(direct_preferred_max_age_s(observation(0x111, 6, 100)) * 1000 == kAlertMaxAgeMs);
}

TEST_CASE("traffic: a parked aircraft keeps its direct report until the next one is due") {
    CHECK(direct_preferred_max_age_s(parked(0x111, 6, 100)) == adsl::kGroundReportPeriodS);

    TrafficTable table;
    table.update(parked(0x111, 6, 100), 100);
    const int index = table.find(6, 0x111);
    REQUIRE(index >= 0);

    table.update(parked(0x111, 6, 106, model::Source::AdslUplink), 106);
    CHECK(table.at(index)->observation.source == model::Source::AdslDirect);

    table.update(parked(0x111, 6, 111, model::Source::AdslUplink), 111);
    CHECK(table.at(index)->observation.source == model::Source::AdslUplink);
}

TEST_CASE("traffic: our own address is not traffic, whoever reports it") {
    TrafficTable table;
    table.set_own_address(58, 0xC5D804);
    CHECK(table.update(observation(0xC5D804, 58, 100, model::Source::AdslUplink), 100) < 0);
    CHECK(table.update(observation(0xC5D804, 58, 100, model::Source::AdslDirect), 100) < 0);
    CHECK(table.count() == 0);
    CHECK(table.update(observation(0xC5D805, 58, 100, model::Source::AdslUplink), 100) >= 0);
    CHECK(table.count() == 1);
    CHECK(table.update(observation(0xC5D804, 6, 100, model::Source::AdslDirect), 100) >= 0);
    CHECK(table.count() == 2);
}

TEST_CASE("traffic: age-out removes stale entries") {
    TrafficTable table;
    table.update(observation(0x1, 6, 100), 100);
    table.update(observation(0x2, 6, 120), 120);
    table.age_out(124);
    CHECK(table.find(6, 0x1) == -1);
    CHECK(table.find(6, 0x2) >= 0);
}

TEST_CASE("traffic: an airborne aircraft is drawn for six of its own bursts and no longer" *
          doctest::test_suite("main")) {
    TrafficTable table;
    table.update(observation(0x1, 6, 100), 100);
    table.age_out(100 + kAirborneTargetForgetS);
    CHECK(table.find(6, 0x1) >= 0);
    table.age_out(100 + kAirborneTargetForgetS + 1);
    CHECK(table.find(6, 0x1) == -1);
}

TEST_CASE("traffic: a parked aircraft is drawn for six of its own bursts, which is a minute" *
          doctest::test_suite("main")) {
    TrafficTable table;
    table.update(parked(0x1, 6, 100), 100);
    CHECK(kGroundTargetForgetS == 60);

    table.age_out(100 + kAirborneTargetForgetS + 1);
    CHECK(table.find(6, 0x1) >= 0);
    table.age_out(100 + kGroundTargetForgetS);
    CHECK(table.find(6, 0x1) >= 0);
    table.age_out(100 + kGroundTargetForgetS + 1);
    CHECK(table.find(6, 0x1) == -1);
}

TEST_CASE("traffic: a takeoff shortens the lease on the burst that announces it") {
    TrafficTable table;
    table.update(parked(0x1, 6, 100), 100);
    table.update(observation(0x1, 6, 110), 110);
    table.age_out(110 + kAirborneTargetForgetS + 1);
    CHECK(table.find(6, 0x1) == -1);
}

TEST_CASE("traffic: the plot, the annunciator and the formation lose an aircraft together") {
    TrafficTable table;
    AlarmTracker tracker;
    formation::Tracker wingmen;

    model::AircraftObservation wingman{};
    uint32_t heard_ms = 0;
    for (uint32_t now_ms = 1000; now_ms <= 1000 + formation::kTogetherHoldMs + 1000;
         now_ms += 1000) {
        const model::Ownship own = flying(40, 90, 0, now_ms);
        wingman = target_at(own, -60, -120, 10, 40, 90, now_ms);
        table.update(wingman, wingman.received.at_s);
        tracker.update(own, wingman, now_ms);
        wingmen.observe(own, wingman, {}, now_ms);
        heard_ms = now_ms;
    }
    tracker.dismiss();
    REQUIRE(wingmen.members() == 1);
    REQUIRE(tracker.dismissed());

    const uint32_t heard_s = wingman.received.at_s;
    const uint32_t lease_ms = forget_ms(wingman);
    table.age_out(heard_s + forget_s(wingman));
    tracker.forget_stale(heard_ms + lease_ms);
    wingmen.forget_stale(heard_ms + lease_ms);
    CHECK(table.find(6, 0x314159) >= 0);
    CHECK(tracker.dismissed());
    CHECK(wingmen.members() == 1);

    table.age_out(heard_s + forget_s(wingman) + 1);
    tracker.forget_stale(heard_ms + lease_ms + 1);
    wingmen.forget_stale(heard_ms + lease_ms + 1);
    CHECK(table.find(6, 0x314159) == -1);
    CHECK_FALSE(tracker.dismissed());
    CHECK(wingmen.members() == 0);
}

TEST_CASE("traffic: a full table keeps its nearest aircraft, whatever floods in farther away") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);
    const auto at = [&](uint32_t address, int north_m, model::Source source, uint32_t now_ms) {
        model::AircraftObservation observation = target_at(own, north_m, 0, 0, 30, 0);
        observation.address = address;
        observation.source = source;
        observation.received.at_s = now_ms;
        return observation;
    };
    REQUIRE(table.update(at(0xAAAAAA, 1000, model::Source::AdslDirect, 100), 100) >= 0);
    for (int i = 1; i < TrafficTable::kMaxTargets; i++)
        REQUIRE(table.update(at(0x100000u + i, 10000 + i * 100, model::Source::AdslUplink, 101),
                             101) >= 0);
    for (uint32_t i = 0; i < 20; i++)
        CHECK(table.update(at(0x200000u + i, 25000, model::Source::AdslUplink, 102), 102) < 0);
    CHECK(table.find(6, 0xAAAAAA) >= 0);

    CHECK(table.update(at(0x300000, 2000, model::Source::AdslUplink, 103), 103) >= 0);
    CHECK(table.find(6, 0x100000u + TrafficTable::kMaxTargets - 1) < 0);
    CHECK(table.find(6, 0xAAAAAA) >= 0);
}

TEST_CASE("traffic: overflow drops oldest non-threat, keeps active alarms") {
    TrafficTable table;
    for (int i = 0; i < TrafficTable::kMaxTargets; i++) {
        int index = table.update(observation(0x1000 + i, 6, 100 + i), 200);
        REQUIRE(index >= 0);
    }
    int oldest = table.find(6, 0x1000);
    table.at(oldest)->alarm_level = Level::Advisory;
    int index = table.update(observation(0x9999, 6, 300), 300);
    CHECK(index >= 0);
    CHECK(table.find(6, 0x1000) >= 0);
}

TEST_CASE("traffic: a slot handed to a new aircraft keeps nothing of the last one's standing") {
    const auto standing = [](TrafficTable& table, int index) {
        table.at(index)->in_formation = true;
        table.at(index)->alarm_dismissed = true;
    };
    const auto fresh = [](const TrafficTable& table, int index) {
        return index >= 0 && !table.at(index)->in_formation && !table.at(index)->alarm_dismissed;
    };

    TrafficTable full;
    for (int i = 0; i < TrafficTable::kMaxTargets; i++)
        standing(full, full.update(observation(0x1000 + i, 6, 100 + i), 200));
    CHECK(fresh(full, full.update(observation(0x9999, 6, 300), 300)));

    TrafficTable aged;
    standing(aged, aged.update(observation(0x1, 6, 100), 100));
    aged.age_out(100 + kAirborneTargetForgetS + 1);
    REQUIRE(aged.count() == 0);
    CHECK(fresh(aged, aged.update(observation(0x2, 6, 120), 120)));
}

TEST_CASE("traffic: a table full of parked aircraft gives way to one in the air, however far") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);
    for (int i = 0; i < TrafficTable::kMaxTargets; i++) {
        model::AircraftObservation apron = target_at(own, 200 + 10 * i, 0, 0, 0, 0);
        apron.address = 0x100000u + static_cast<uint32_t>(i);
        apron.received.at_s = 100;
        apron.flight_state = static_cast<uint8_t>(flight::FlightState::Ground);
        REQUIRE(table.update(apron, 100) >= 0);
    }

    model::AircraftObservation arriving = target_at(own, 8000, 0, 0, 40, 180);
    arriving.address = 0x200000;
    arriving.received.at_s = 100;
    arriving.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    CHECK(table.update(arriving, 100) >= 0);
    CHECK(table.find(6, 0x200000) >= 0);
    CHECK(table.count() == TrafficTable::kMaxTargets);
}

TEST_CASE("traffic: the age-out is a difference, whichever side of the wrap the stamps fell") {
    TrafficTable table;
    const uint32_t utc_s = 0xFFFFFFF0u;
    table.update(observation(0x1, 6, utc_s), utc_s);
    table.update(observation(0x2, 6, utc_s + 20u), utc_s + 20u);
    const uint32_t later = utc_s + 25u;
    table.age_out(later);
    CHECK(table.find(6, 0x1) == -1);
    CHECK(table.find(6, 0x2) >= 0);
    TrafficTable full;
    for (uint32_t i = 0; i < static_cast<uint32_t>(TrafficTable::kMaxTargets); i++)
        REQUIRE(full.update(observation(0x2000u + i, 6, utc_s + i), utc_s + i) >= 0);
    const uint32_t newcomer = utc_s + 60u;
    CHECK(full.update(observation(0x9999, 6, newcomer), newcomer) >= 0);
    CHECK(full.find(6, 0x2000) == -1);
    CHECK(full.find(6, 0x2001) >= 0);
}

TEST_CASE("alarm: a target is announced and forgotten across the 49.7-day wrap") {
    AlarmTracker tracker;
    const model::Ownship own = flying(30, 0);
    const uint32_t before = 0xFFFFF000u;

    model::AircraftObservation target = target_at(own, 400, 0, 0, 30, 180, before);
    REQUIRE(tracker.update(own, target, before).notify);
    CHECK(tracker.announced_level(before) == Level::Advisory);

    const uint32_t after = before + 3000u;
    target.received.at_s += 3;
    tracker.update(own, target, after);
    CHECK(tracker.announced_level(after) == Level::Advisory);

    CHECK(tracker.announced_level(after + kAlertMaxAgeMs + 1u) == Level::None);
    const uint32_t lease_ms = kAirborneTargetForgetS * 1000u;
    tracker.forget_stale(after + lease_ms + 1u);
    CHECK(tracker.announced_level(after + lease_ms + 1u) == Level::None);
}

TEST_CASE("traffic: a turn rate the sender reports is the target's turn at once") {
    TrafficTable table;
    model::AircraftObservation circling = observation(0x111, 6, 100, model::Source::Alptas);
    circling.speed_valid = true;
    circling.turn_valid = true;
    circling.turn_cdps = -1520;
    const int index = table.update(circling, 100);
    REQUIRE(index >= 0);
    CHECK(table.at(index)->turn.valid);
    CHECK(table.at(index)->turn.rate_dps == -15);
}

TEST_CASE("traffic: an expired observation never evicts a live aircraft from a full table") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);
    const auto at = [&](uint32_t address, int north_m, uint32_t at_s) {
        model::AircraftObservation entry = target_at(own, north_m, 0, 0, 30, 0);
        entry.address = address;
        entry.source = model::Source::Adsb;
        entry.received.at_s = at_s;
        return entry;
    };
    for (int i = 0; i < TrafficTable::kMaxTargets; i++)
        REQUIRE(table.update(at(0x100000u + static_cast<uint32_t>(i), 10000 + i * 100, 100), 100) >=
                0);

    const uint32_t expired_s = 100 - kAirborneTargetForgetS - 1;
    CHECK(table.update(at(0x200000, 1000, expired_s), 100) < 0);
    CHECK(table.find(6, 0x200000) < 0);
    CHECK(table.find(6, 0x100000u + TrafficTable::kMaxTargets - 1) >= 0);
    CHECK(table.count() == TrafficTable::kMaxTargets);
}
