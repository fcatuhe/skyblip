#include <cmath>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/traffic/alarm.h"
#include "core/traffic/sanity.h"
#include "core/traffic/table.h"
#include "doctest/doctest.h"
#include "test/support/traffic_scene.h"

using namespace skyblip;
using namespace skyblip::traffic;

namespace {

double free_space_loss_db(int32_t range_m) {
    return 32.44 + 20.0 * std::log10(868.2) + 20.0 * std::log10(range_m / 1000.0);
}

}

TEST_CASE("traffic: a target further away than the radio can hear is a mis-decode" *
          doctest::test_suite("main")) {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);

    model::AircraftObservation near_by = target_at(own, 10000, 0, 0, 30, 180);
    near_by.address = 0x4A0001;
    CHECK(table.update(near_by, 100) >= 0);

    model::AircraftObservation ghost = target_at(own, 100000, 0, 0, 30, 180);
    ghost.address = 0x4A0002;
    CHECK(table.update(ghost, 100) < 0);
    CHECK(table.count() == 1);
    CHECK(table.implausible() == 1);

    model::AircraftObservation high = target_at(own, 0, 0, 60000, 0, 0);
    high.address = 0x4A0003;
    CHECK(table.update(high, 100) < 0);
    CHECK(table.count() == 1);
    CHECK(table.implausible() == 2);
}

TEST_CASE("traffic: the plausibility gate is exact at its own boundary") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);
    int32_t slant_m = 0;

    model::AircraftObservation on_limit =
        target_at(own, kPlausibleRangeCeilingM - 1, 0, 0, 30, 180);
    CHECK(range_check(own, on_limit, slant_m) == Plausibility::Believable);
    CHECK(slant_m <= kPlausibleRangeCeilingM);

    model::AircraftObservation past_limit =
        target_at(own, kPlausibleRangeCeilingM + 100, 0, 0, 30, 180);
    CHECK(range_check(own, past_limit, slant_m) == Plausibility::TooFar);
    CHECK(slant_m > kPlausibleRangeCeilingM);

    CHECK(free_space_loss_db(kPlausibleRangeCeilingM) >= 120);
    CHECK(free_space_loss_db(kPlausibleRangeCeilingM / 2) < 121);

    CHECK(kPlausibleRangeCeilingM > 4 * kAdvisoryDistanceM);
}

TEST_CASE("traffic: with no fix of our own nothing is refused for being far away") {
    model::Ownship own = flying(30, 0);
    own.fix_valid = false;
    TrafficTable table;
    table.set_own_reference(own);

    model::AircraftObservation far_away = target_at(flying(30, 0), 100000, 0, 0, 30, 180);
    CHECK(table.update(far_away, 100) >= 0);
    CHECK(table.implausible() == 0);

    int32_t slant_m = 0;
    model::AircraftObservation positionless = far_away;
    positionless.position_valid = false;
    CHECK(range_check(flying(30, 0), positionless, slant_m) == Plausibility::NoReference);
}

TEST_CASE("traffic: a table with no reference set behaves exactly as it did before") {
    TrafficTable table;
    model::AircraftObservation far_away = target_at(flying(30, 0), 250000, 0, 0, 30, 180);
    CHECK(table.update(far_away, 100) >= 0);
    CHECK(table.count() == 1);
    CHECK(table.implausible() == 0);
}

TEST_CASE("traffic: a ghost in a relayed frame does not take the good targets with it") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);

    model::AircraftObservation good = target_at(own, 2000, 500, 100, 30, 90);
    good.address = 0x4B0001;
    good.source = model::Source::AdslUplink;
    model::AircraftObservation ghost = target_at(own, 400000, -200000, 0, 30, 270);
    ghost.address = 0x4B0002;
    ghost.source = model::Source::AdslUplink;
    model::AircraftObservation also_good = target_at(own, -1500, 800, -200, 25, 180);
    also_good.address = 0x4B0003;
    also_good.source = model::Source::AdslUplink;

    CHECK(table.update(good, 100) >= 0);
    CHECK(table.update(ghost, 100) < 0);
    CHECK(table.update(also_good, 100) >= 0);
    CHECK(table.count() == 2);
    CHECK(table.find(6, 0x4B0001) >= 0);
    CHECK(table.find(6, 0x4B0002) == -1);
    CHECK(table.find(6, 0x4B0003) >= 0);
    CHECK(table.implausible() == 1);
}

TEST_CASE("traffic: a mis-decode of a tracked aircraft does not move the aircraft") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);

    model::AircraftObservation real_target = target_at(own, 1200, 0, 0, 30, 180, 100000);
    real_target.address = 0x4C0001;
    const int index = table.update(real_target, 100);
    REQUIRE(index >= 0);
    table.at(index)->alarm_level = Level::Advisory;

    model::AircraftObservation same_aircraft_wrong_place =
        target_at(own, 120000, 0, 0, 30, 180, 101000);
    same_aircraft_wrong_place.address = 0x4C0001;
    CHECK(table.update(same_aircraft_wrong_place, 101) < 0);

    CHECK(table.count() == 1);
    CHECK(table.find(6, 0x4C0001) == index);
    CHECK(table.at(index)->observation.latitude_1e7 == real_target.latitude_1e7);
    CHECK(table.at(index)->observation.received.at_s == real_target.received.at_s);
    CHECK(table.at(index)->alarm_level == Level::Advisory);
}

TEST_CASE("traffic: a relayed target is judged against the two hops it travelled") {
    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);
    int32_t slant_m = 0;

    model::AircraftObservation distant = target_at(own, 45000, 0, 0, 30, 180);
    distant.address = 0x4D0001;
    distant.source = model::Source::AdslDirect;
    CHECK(range_check(own, distant, slant_m) == Plausibility::TooFar);
    CHECK(table.update(distant, 100) < 0);

    distant.source = model::Source::AdslUplink;
    CHECK(range_check(own, distant, slant_m) == Plausibility::Believable);
    CHECK(table.update(distant, 100) >= 0);
    CHECK(table.count() == 1);

    CHECK(plausible_range_m(model::Source::Alptas) == kPlausibleRangeCeilingM);
    CHECK(plausible_range_m(model::Source::AdslDirect) == kPlausibleRangeCeilingM);
    CHECK(plausible_range_m(model::Source::AdslUplink) == kRelayedRangeCeilingM);

    model::AircraftObservation relayed_ghost = target_at(own, 200000, 0, 0, 30, 180);
    relayed_ghost.address = 0x4D0002;
    relayed_ghost.source = model::Source::AdslUplink;
    CHECK(table.update(relayed_ghost, 100) < 0);
    CHECK(table.count() == 1);
    CHECK(table.implausible() == 2);
}

TEST_CASE("traffic: an ADS-B target is judged against the radio horizon between two aircraft") {
    const double effective_radius_m = 4.0 / 3.0 * 6371000.0;
    const double fl600_m = 60000 * 0.3048;
    const double horizon_m = 2 * std::sqrt(2 * effective_radius_m * fl600_m);
    CHECK(kAdsbRangeCeilingM >= horizon_m);
    CHECK(kAdsbRangeCeilingM - horizon_m < 1000);
    CHECK(plausible_range_m(model::Source::Adsb) == kAdsbRangeCeilingM);

    const model::Ownship own = flying(30, 0);
    TrafficTable table;
    table.set_own_reference(own);
    model::AircraftObservation heard = target_at(own, 400000, 0, 0, 230, 180);
    heard.address = 0x4E0001;
    heard.source = model::Source::Adsb;
    int32_t slant_m = 0;
    CHECK(range_check(own, heard, slant_m) == Plausibility::Believable);
    CHECK(table.update(heard, 100) >= 0);
    CHECK(table.implausible() == 0);

    model::AircraftObservation ghost = target_at(own, kAdsbRangeCeilingM + 1000, 0, 0, 230, 180);
    ghost.address = 0x4E0002;
    ghost.source = model::Source::Adsb;
    CHECK(range_check(own, ghost, slant_m) == Plausibility::TooFar);
    CHECK(table.update(ghost, 100) < 0);
    CHECK(table.implausible() == 1);
    CHECK(table.count() == 1);
}
