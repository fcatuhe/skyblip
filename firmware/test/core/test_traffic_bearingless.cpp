#include <cstdint>
#include <string>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/traffic/bearingless.h"
#include "doctest/doctest.h"
#include "protocols/adsl/packet.h"

using namespace skyblip;
using namespace skyblip::traffic;

namespace {

constexpr int32_t kOwnFt = 3000;
constexpr uint32_t kNowS = 1000;
constexpr uint32_t kHigher = 0x3C0001;
constexpr uint32_t kLower = 0x3C0002;
constexpr uint32_t kLevel = 0x3C0003;
constexpr uint32_t kOurs = 0x3C0004;

model::Ownship own_at(int32_t feet) {
    model::Ownship own{};
    own.fix_valid = true;
    own.pressure_altitude_valid = true;
    own.pressure_altitude_mm = feet * 3048 / 10;
    return own;
}

model::AircraftObservation placed_adsb(uint32_t address) {
    model::AircraftObservation observation{};
    observation.address = address;
    observation.address_mapping_table = adsl::kAddressTableIcao;
    observation.source = model::Source::Adsb;
    observation.position_valid = true;
    observation.latitude_1e7 = 10000;
    observation.pressure_altitude_valid = true;
    observation.pressure_altitude_ft = kOwnFt;
    observation.received.at_s = kNowS;
    return observation;
}

struct Scene {
    BearinglessTable table;
    TrafficTable placed;
    CallsignTable callsigns;
    BearinglessRow rows[2]{};

    Scene() { placed.set_own_reference(own_at(kOwnFt)); }

    BearinglessRanking rank(int32_t own_ft = kOwnFt) {
        return rank_bearingless(table, placed, callsigns, own_at(own_ft), rows, 2);
    }
};

}

TEST_CASE("bearingless: the nearest in height comes first, and the rest are counted") {
    Scene scene;
    scene.table.update(kHigher, kOwnFt + 1500, kNowS, kNowS);
    scene.table.update(kLower, kOwnFt - 700, kNowS, kNowS);
    scene.table.update(kLevel, kOwnFt + 100, kNowS, kNowS);

    const BearinglessRanking ranking = scene.rank();
    CHECK(ranking.shown == 2);
    CHECK(ranking.more == 1);
    CHECK(scene.rows[0].address == kLevel);
    CHECK(scene.rows[0].up_m == 30);
    CHECK(scene.rows[1].address == kLower);
    CHECK(scene.rows[1].up_m == -213);
}

TEST_CASE("bearingless: a tie in height goes to the newer reading") {
    Scene scene;
    scene.table.update(kHigher, kOwnFt + 500, kNowS - 5, kNowS);
    scene.table.update(kLower, kOwnFt - 500, kNowS, kNowS);

    scene.rank();
    CHECK(scene.rows[0].address == kLower);
    CHECK(scene.rows[1].address == kHigher);
}

TEST_CASE("bearingless: past 2000 ft above or below, a transponder is neither shown nor counted") {
    Scene scene;
    scene.table.update(kHigher, kOwnFt + 2100, kNowS, kNowS);
    scene.table.update(kLower, kOwnFt - 2100, kNowS, kNowS);
    scene.table.update(kLevel, kOwnFt + 1900, kNowS, kNowS);

    const BearinglessRanking ranking = scene.rank();
    CHECK(ranking.shown == 1);
    CHECK(ranking.more == 0);
    CHECK(scene.rows[0].address == kLevel);
}

TEST_CASE("bearingless: a transponder the radar already places is left out") {
    Scene scene;
    scene.table.update(kLevel, kOwnFt, kNowS, kNowS);
    scene.table.update(kHigher, kOwnFt + 300, kNowS, kNowS);
    REQUIRE(scene.placed.update(placed_adsb(kLevel), kNowS) >= 0);

    const BearinglessRanking ranking = scene.rank();
    CHECK(ranking.shown == 1);
    CHECK(ranking.more == 0);
    CHECK(scene.rows[0].address == kHigher);
}

TEST_CASE("bearingless: our own transponder is never held, set before or after it is heard") {
    Scene scene;
    scene.table.update(kOurs, kOwnFt, kNowS, kNowS);
    scene.table.set_aircraft_address(kOurs);
    CHECK(scene.table.count() == 0);

    scene.table.update(kOurs, kOwnFt, kNowS, kNowS);
    CHECK(scene.table.count() == 0);
    CHECK(scene.rank().shown == 0);
}

TEST_CASE("bearingless: a reading is forgotten 30 s after it was taken") {
    Scene scene;
    scene.table.update(kLevel, kOwnFt, kNowS, kNowS);
    scene.table.age_out(kNowS + BearinglessTable::kBearinglessForgetS);
    CHECK(scene.table.count() == 1);

    scene.table.age_out(kNowS + BearinglessTable::kBearinglessForgetS + 1);
    CHECK(scene.table.count() == 0);
}

TEST_CASE("bearingless: a newer reading replaces the held one, and an older one is ignored") {
    Scene scene;
    scene.table.update(kLevel, kOwnFt + 400, kNowS, kNowS);
    scene.table.update(kLevel, kOwnFt + 900, kNowS - 3, kNowS);
    scene.rank();
    CHECK(scene.rows[0].up_m == 122);

    scene.table.update(kLevel, kOwnFt - 400, kNowS + 2, kNowS + 2);
    scene.rank();
    CHECK(scene.rows[0].up_m == -122);
    CHECK(scene.table.count() == 1);
}

TEST_CASE("bearingless: without our pressure altitude, nothing can be ranked") {
    Scene scene;
    scene.table.update(kLevel, kOwnFt, kNowS, kNowS);
    model::Ownship own = own_at(kOwnFt);
    own.pressure_altitude_valid = false;

    const BearinglessRanking ranking =
        rank_bearingless(scene.table, scene.placed, scene.callsigns, own, scene.rows, 2);
    CHECK(ranking.shown == 0);
    CHECK(ranking.more == 0);
}

TEST_CASE("bearingless: without our pressure altitude, a full table drops the oldest reading") {
    Scene scene;
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++)
        scene.table.update(0x3D0000 + static_cast<uint32_t>(i), kOwnFt,
                           kNowS + static_cast<uint32_t>(i), kNowS + static_cast<uint32_t>(i));
    scene.table.update(kLevel, kOwnFt, kNowS + 20, kNowS + 20);

    CHECK(scene.table.count() == BearinglessTable::kMaxBearingless);
    bool oldest_kept = false, newest_kept = false;
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++) {
        oldest_kept |= scene.table.at(i)->address == 0x3D0000;
        newest_kept |= scene.table.at(i)->address == kLevel;
    }
    CHECK_FALSE(oldest_kept);
    CHECK(newest_kept);
}

TEST_CASE(
    "bearingless: a full table drops the reading farthest in height, and refuses a farther one") {
    Scene scene;
    scene.table.set_own_reference(own_at(kOwnFt));
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++)
        scene.table.update(0x3D0000 + static_cast<uint32_t>(i), kOwnFt + 3000 + 100 * i,
                           kNowS + static_cast<uint32_t>(i), kNowS + static_cast<uint32_t>(i));
    scene.table.update(kLevel, kOwnFt, kNowS - 10, kNowS + 15);
    scene.table.update(kHigher, kOwnFt + 9000, kNowS + 20, kNowS + 20);

    CHECK(scene.table.count() == BearinglessTable::kMaxBearingless);
    bool farthest_kept = false, level_kept = false, higher_kept = false;
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++) {
        farthest_kept |=
            scene.table.at(i)->address == 0x3D0000 + BearinglessTable::kMaxBearingless - 1;
        level_kept |= scene.table.at(i)->address == kLevel;
        higher_kept |= scene.table.at(i)->address == kHigher;
    }
    CHECK_FALSE(farthest_kept);
    CHECK(level_kept);
    CHECK_FALSE(higher_kept);
}

TEST_CASE("bearingless: an expired reading is ignored and never evicts a live transponder") {
    Scene scene;
    scene.table.set_own_reference(own_at(kOwnFt));
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++)
        scene.table.update(0x3D0000 + static_cast<uint32_t>(i), kOwnFt + 3000 + 100 * i, kNowS,
                           kNowS);

    scene.table.update(kLevel, kOwnFt, kNowS - BearinglessTable::kBearinglessForgetS - 1, kNowS);

    CHECK(scene.table.count() == BearinglessTable::kMaxBearingless);
    bool expired_held = false;
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++)
        expired_held |= scene.table.at(i)->address == kLevel;
    CHECK_FALSE(expired_held);
}

TEST_CASE(
    "bearingless: an expired held slot yields to a live reading before any live slot is evicted") {
    Scene scene;
    scene.table.set_own_reference(own_at(kOwnFt));
    scene.table.update(kLevel, kOwnFt, kNowS, kNowS);
    const uint32_t later = kNowS + BearinglessTable::kBearinglessForgetS + 1;
    for (int i = 0; i < BearinglessTable::kMaxBearingless - 1; i++)
        scene.table.update(0x3D0000 + static_cast<uint32_t>(i), kOwnFt + 1000 + 100 * i, later,
                           later);

    scene.table.update(kHigher, kOwnFt + 500, later, later);
    scene.table.age_out(later);

    CHECK(scene.table.count() == BearinglessTable::kMaxBearingless);
    bool expired_held = false, live_held = false;
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++) {
        expired_held |= scene.table.at(i)->address == kLevel;
        live_held |= scene.table.at(i)->address == kHigher;
    }
    CHECK_FALSE(expired_held);
    CHECK(live_held);
}

TEST_CASE("bearingless: a row carries the callsign the aircraft gave, when it gave one") {
    Scene scene;
    scene.table.update(kLevel, kOwnFt, kNowS, kNowS);
    scene.callsigns.learn(adsl::kAddressTableIcao, kLevel, "DLH4AB", kNowS);

    scene.rank();
    REQUIRE(scene.rows[0].callsign != nullptr);
    CHECK(std::string(scene.rows[0].callsign) == "DLH4AB");
}
