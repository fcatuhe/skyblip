#include <algorithm>
#include <cstdlib>
#include <map>
#include <vector>

#include "core/crypto/ed25519.h"
#include "core/flight/state.h"
#include "core/settings/address.h"
#include "core/uplink/relay_table.h"
#include "doctest/doctest.h"
#include "protocols/adsl/packet.h"
#include "protocols/adsl/uplink.h"
#include "protocols/common/geometry.h"

using namespace skyblip;
using namespace skyblip::uplink;

namespace {

constexpr uint32_t kUtcS = 1785628800;
constexpr StationPosition kStation{485000000, 85000000, 200};
constexpr int32_t kMetreOfLatitude1e7 = 90;
constexpr uint32_t kStationAddress = 0x000042;

model::AircraftObservation aircraft(uint32_t address, int32_t north_m = 1000) {
    model::AircraftObservation out{};
    out.address = address;
    out.address_mapping_table = adsl::kAddressTableFlarm;
    out.aircraft_category = 4;
    out.latitude_1e7 = kStation.latitude_1e7 + north_m * kMetreOfLatitude1e7;
    out.longitude_1e7 = kStation.longitude_1e7;
    out.position_valid = true;
    out.altitude_m = 1000;
    out.altitude_valid = true;
    out.speed_valid = true;
    return out;
}

struct Relay {
    RelayTable table;
    NotTrackedList not_tracked;

    bool ingest(const model::AircraftObservation& observation, uint32_t at_s = kUtcS,
                int32_t at_ms = 0, RelayMode mode = RelayMode::Normal) {
        return table.ingest(observation, at_s, at_ms, kStation, not_tracked, mode);
    }

    std::vector<model::AircraftObservation> batch(uint32_t at_s, int32_t at_ms = 0,
                                                  int max_count = RelayTable::kBatchTargets) {
        model::AircraftObservation out[RelayTable::kBatchTargets];
        const int count = table.select_batch(at_s, at_ms, kStation, out, max_count);
        return {out, out + count};
    }
};

void block(NotTrackedList& list, uint32_t entry) {
    constexpr crypto::Ed25519::Seed kSeed{7};
    std::vector<uint8_t> blob{'S', 'K', 'P', 'N', 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0};
    for (int i = 0; i < 4; i++) blob.push_back(static_cast<uint8_t>(entry >> (8 * i)));
    const crypto::Ed25519::Signature signature = crypto::Ed25519::sign(kSeed, blob);
    blob.insert(blob.end(), signature.begin(), signature.end());
    REQUIRE(list.load(blob, crypto::Ed25519::public_key_of(kSeed)) == Status::Ok);
}

}

TEST_CASE("relay table: an aircraft that asked not to be tracked is never relayed" *
          doctest::test_suite("main")) {
    Relay relay;
    model::AircraftObservation no_track = aircraft(1);
    no_track.no_track = true;
    CHECK_FALSE(relay.ingest(no_track));
    model::AircraftObservation stealth = aircraft(2);
    stealth.stealth = true;
    CHECK_FALSE(relay.ingest(stealth));
    block(relay.not_tracked, (uint32_t{adsl::kAddressTableFlarm} << 24) | 3);
    CHECK_FALSE(relay.ingest(aircraft(3)));
    CHECK(relay.ingest(aircraft(4)));
    CHECK(relay.table.size() == 1);
}

TEST_CASE("relay table: an aircraft that turns no-track or is listed leaves the table at once") {
    Relay relay;
    REQUIRE(relay.ingest(aircraft(1)));
    REQUIRE(relay.ingest(aircraft(2)));
    model::AircraftObservation no_track = aircraft(1);
    no_track.no_track = true;
    CHECK_FALSE(relay.ingest(no_track));
    CHECK(relay.table.size() == 1);
    block(relay.not_tracked, (uint32_t{adsl::kAddressTableFlarm} << 24) | 2);
    CHECK_FALSE(relay.ingest(aircraft(2)));
    CHECK(relay.table.size() == 0);
}

TEST_CASE("relay table: normal reaches 30 km and wide 100 km") {
    Relay relay;
    CHECK(relay.ingest(aircraft(1, 29900)));
    CHECK(relay.ingest(aircraft(2, -29900)));
    CHECK_FALSE(relay.ingest(aircraft(3, 30200)));
    CHECK(relay.ingest(aircraft(3, 30200), kUtcS, 0, RelayMode::Wide));
    CHECK(relay.ingest(aircraft(4, 99700), kUtcS, 0, RelayMode::Wide));
    CHECK_FALSE(relay.ingest(aircraft(5, 100500), kUtcS, 0, RelayMode::Wide));
}

TEST_CASE("relay table: the ceiling is measured from the station, 3000 m normal and 10000 wide") {
    Relay relay;
    model::AircraftObservation high = aircraft(1);
    high.altitude_m = kStation.altitude_m + 3000;
    CHECK(relay.ingest(high));
    high.address = 2;
    high.altitude_m++;
    CHECK_FALSE(relay.ingest(high));
    CHECK(relay.ingest(high, kUtcS, 0, RelayMode::Wide));
    high.address = 3;
    high.altitude_m = kStation.altitude_m + 10001;
    CHECK_FALSE(relay.ingest(high, kUtcS, 0, RelayMode::Wide));
}

TEST_CASE("relay table: without an altitude only an aircraft on the ground is under the ceiling") {
    Relay relay;
    model::AircraftObservation unknown = aircraft(1);
    unknown.altitude_valid = false;
    CHECK_FALSE(relay.ingest(unknown));
    unknown.flight_state = static_cast<uint8_t>(flight::FlightState::Ground);
    CHECK(relay.ingest(unknown));
}

TEST_CASE("relay table: a fix over 10 s old or in the future is refused") {
    Relay relay;
    model::AircraftObservation late = aircraft(1);
    late.fix_age_ms = 10001;
    CHECK_FALSE(relay.ingest(late));
    late.fix_age_ms = -1;
    CHECK_FALSE(relay.ingest(late));
    late.fix_age_ms = 10000;
    CHECK(relay.ingest(late));
}

TEST_CASE("relay table: a record that cannot be carried to the slot is refused") {
    Relay relay;
    model::AircraftObservation still = aircraft(1);
    still.speed_valid = false;
    CHECK_FALSE(relay.ingest(still));
    model::AircraftObservation nowhere = aircraft(1);
    nowhere.position_valid = false;
    CHECK_FALSE(relay.ingest(nowhere));
    CHECK_FALSE(relay.ingest(aircraft(0)));
}

TEST_CASE("relay table: the freshest fix wins whichever feed it came by, per table and address") {
    Relay relay;
    model::AircraftObservation first = aircraft(1, 1000);
    first.fix_age_ms = 1000;
    REQUIRE(relay.ingest(first, kUtcS + 5));
    model::AircraftObservation older = aircraft(1, 2000);
    older.fix_age_ms = 3000;
    CHECK_FALSE(relay.ingest(older, kUtcS + 6));
    model::AircraftObservation newer = aircraft(1, 3000);
    newer.fix_age_ms = 1500;
    CHECK(relay.ingest(newer, kUtcS + 6));
    model::AircraftObservation other_table = aircraft(1, 4000);
    other_table.address_mapping_table = adsl::kAddressTableIcao;
    CHECK(relay.ingest(other_table, kUtcS + 6));
    CHECK(relay.table.size() == 2);
    const auto batch = relay.batch(kUtcS + 6);
    REQUIRE(batch.size() == 2);
    CHECK(batch[0].latitude_1e7 == newer.latitude_1e7);
    CHECK(batch[0].fix_age_ms == 1500);
}

TEST_CASE("relay table: a record is carried along its motion to the instant it is sent" *
          doctest::test_suite("main")) {
    Relay relay;
    model::AircraftObservation east = aircraft(1);
    east.speed_q = 200;
    east.track_c9 = 128;
    east.climb_e8 = 16;
    east.climb_valid = true;
    east.fix_age_ms = 1000;
    REQUIRE(relay.ingest(east, kUtcS));
    const auto batch = relay.batch(kUtcS + 2, 300);
    REQUIRE(batch.size() == 1);
    CHECK(batch[0].fix_age_ms == 3300);
    CHECK(batch[0].altitude_m == 1007);
    CHECK(std::abs(batch[0].latitude_1e7 - east.latitude_1e7) <= 5);
    const wire::NorthEast moved = wire::north_east_m(east.latitude_1e7, east.longitude_1e7,
                                                     batch[0].latitude_1e7, batch[0].longitude_1e7);
    CHECK(moved.north_m == 0);
    CHECK(moved.east_m == 165);
}

TEST_CASE("relay table: carrying a record never renews it, so it is gone 10 s after its fix" *
          doctest::test_suite("main")) {
    Relay relay;
    model::AircraftObservation target = aircraft(1);
    target.fix_age_ms = 4000;
    REQUIRE(relay.ingest(target, kUtcS));
    CHECK(relay.batch(kUtcS + 3).at(0).fix_age_ms == 7000);
    CHECK(relay.batch(kUtcS + 6).at(0).fix_age_ms == 10000);
    CHECK(relay.table.size() == 1);
    CHECK(relay.batch(kUtcS + 8, 1).empty());
    CHECK(relay.table.size() == 0);
}

TEST_CASE("relay table: a clock set back drops the fixes it leaves in the future") {
    Relay relay;
    REQUIRE(relay.ingest(aircraft(1), kUtcS + 100));
    CHECK(relay.batch(kUtcS).empty());
    CHECK(relay.ingest(aircraft(1), kUtcS));
    CHECK(relay.batch(kUtcS).size() == 1);
}

TEST_CASE("relay table: a batch takes the nearest first, ten at most") {
    Relay relay;
    for (uint32_t i = 12; i >= 1; i--)
        REQUIRE(relay.ingest(aircraft(i, static_cast<int32_t>(i) * 1000)));
    const auto near = relay.batch(kUtcS, 300, 50);
    REQUIRE(near.size() == 10);
    for (uint32_t i = 0; i < 10; i++) CHECK(near[i].address == i + 1);
    const auto rest = relay.batch(kUtcS, 320, 50);
    REQUIRE(rest.size() == 2);
    CHECK(rest[0].address == 11);
    CHECK(relay.batch(kUtcS, 340).empty());
    CHECK(relay.batch(kUtcS + 2, 300, 0).empty());
    CHECK(relay.batch(kUtcS + 2, 300, -1).empty());
    CHECK(relay.batch(kUtcS + 2, 300, 3).size() == 3);
}

TEST_CASE("relay table: a full table is sent whole every 2 to 3 seconds, at four frames a second" *
          doctest::test_suite("main")) {
    Relay relay;
    std::map<uint32_t, int64_t> sent_at_ms;
    int64_t longest_ms = 0;
    int64_t shortest_ms = INT64_MAX;
    for (uint32_t second = 0; second < 30; second++) {
        for (uint32_t i = 1; i <= RelayTable::kCapacity; i++)
            REQUIRE(relay.ingest(aircraft(i, static_cast<int32_t>(i) * 400), kUtcS + second));
        for (const int32_t phase_ms : {215, 265, 315, 365}) {
            for (const auto& target : relay.batch(kUtcS + second, phase_ms)) {
                const int64_t at_ms = int64_t{second} * 1000 + phase_ms;
                const auto before = sent_at_ms.find(target.address);
                if (before != sent_at_ms.end()) {
                    longest_ms = std::max(longest_ms, at_ms - before->second);
                    shortest_ms = std::min(shortest_ms, at_ms - before->second);
                }
                sent_at_ms[target.address] = at_ms;
            }
        }
    }
    CHECK(sent_at_ms.size() == RelayTable::kCapacity);
    CHECK(shortest_ms >= 2000);
    CHECK(longest_ms <= 3000);
}

TEST_CASE("relay table: with too few frames for the traffic every aircraft still gets its turn") {
    Relay relay;
    std::map<uint32_t, int> sent;
    for (uint32_t second = 0; second < 21; second++) {
        for (uint32_t i = 1; i <= RelayTable::kCapacity; i++)
            REQUIRE(relay.ingest(aircraft(i, static_cast<int32_t>(i) * 400), kUtcS + second));
        for (const auto& target : relay.batch(kUtcS + second, 300)) sent[target.address]++;
    }
    REQUIRE(sent.size() == RelayTable::kCapacity);
    for (const auto& [address, times] : sent) {
        CAPTURE(address);
        CHECK(times >= 3);
        CHECK(times <= 4);
    }
}

TEST_CASE("relay table: a full table keeps the nearest aircraft") {
    Relay relay;
    for (uint32_t i = 1; i <= RelayTable::kCapacity; i++)
        REQUIRE(relay.ingest(aircraft(i, 1000 + static_cast<int32_t>(i) * 100)));
    CHECK_FALSE(relay.ingest(aircraft(100, 9000)));
    CHECK(relay.ingest(aircraft(101, 500)));
    CHECK(relay.table.size() == RelayTable::kCapacity);
    CHECK(relay.batch(kUtcS).at(0).address == 101);
    CHECK_FALSE(relay.ingest(aircraft(RelayTable::kCapacity, 9000)));
}

TEST_CASE("relay table: a receiver reads the batch as sent, from the station's skyBlip address" *
          doctest::test_suite("main")) {
    Relay relay;
    model::AircraftObservation target = aircraft(0xDDF99F);
    target.speed_q = 100;
    target.fix_age_ms = 9000;
    REQUIRE(relay.ingest(target));
    const auto batch = relay.batch(kUtcS, 300);
    REQUIRE(batch.size() == 1);
    uint8_t packet[RelayTable::kPacketBytes] = {};
    REQUIRE(relay.table.encode_batch(batch.data(), 1, kUtcS, 300, kStationAddress, packet) ==
            Status::Ok);

    uint8_t expected[RelayTable::kPacketBytes] = {};
    REQUIRE(protocol::AdslUplink{}.encode(batch.data(), 1, kUtcS, 300, kStationAddress, 58,
                                          expected) == Status::Ok);
    CHECK(std::equal(std::begin(packet), std::end(packet), std::begin(expected)));

    model::AircraftObservation heard[1];
    protocol::AdslUplink::DecodeStatistics statistics;
    REQUIRE(protocol::AdslUplink{}.decode(packet, sizeof(packet), kUtcS, 310, heard, 1,
                                          statistics) == Status::Ok);
    REQUIRE(statistics.targets == 1);
    CHECK(heard[0].address == 0xDDF99F);
    CHECK(int(heard[0].address_mapping_table) == int(adsl::kAddressTableFlarm));
    CHECK(std::abs(heard[0].latitude_1e7 - batch[0].latitude_1e7) <= 110);
    CHECK(heard[0].altitude_m == batch[0].altitude_m);
}

TEST_CASE("relay table: an empty, oversized or stale batch is not encoded") {
    const Relay relay;
    uint8_t packet[RelayTable::kPacketBytes] = {};
    model::AircraftObservation targets[RelayTable::kBatchTargets + 1];
    std::fill(std::begin(targets), std::end(targets), aircraft(1));
    const auto encoded = [&](int count) {
        return relay.table.encode_batch(targets, count, kUtcS, 300, kStationAddress, packet);
    };
    CHECK(encoded(0) == Status::Empty);
    CHECK(encoded(RelayTable::kBatchTargets + 1) == Status::Full);
    CHECK(encoded(RelayTable::kBatchTargets) == Status::Ok);
    targets[1].fix_age_ms = 10001;
    CHECK(encoded(2) == Status::Stale);
    targets[1].fix_age_ms = -1;
    CHECK(encoded(2) == Status::Stale);
}

TEST_CASE("relay table: a new list withdraws the aircraft it names and keeps the rest") {
    Relay relay;
    REQUIRE(relay.ingest(aircraft(1)));
    REQUIRE(relay.ingest(aircraft(2)));
    block(relay.not_tracked, (uint32_t{adsl::kAddressTableFlarm} << 24) | 2);
    relay.table.drop_listed(relay.not_tracked);
    CHECK(relay.table.size() == 1);
    const std::vector<model::AircraftObservation> batch = relay.batch(kUtcS);
    REQUIRE(batch.size() == 1);
    CHECK(batch[0].address == 1);
}

TEST_CASE("relay table: an aircraft nobody hears again leaves once its fix is over 10 s old") {
    Relay relay;
    REQUIRE(relay.ingest(aircraft(1)));
    relay.table.drop_aged(kUtcS + 10, 0);
    CHECK(relay.table.size() == 1);
    relay.table.drop_aged(kUtcS + 10, 1);
    CHECK(relay.table.size() == 0);
}

TEST_CASE(
    "relay table: callsigns are queried for OGN DDB tables only, applied, batched and encoded" *
    doctest::test_suite("main")) {
    Relay relay;
    model::AircraftObservation flarm = aircraft(0xDDF99F, 1000);
    model::AircraftObservation adsb = aircraft(0x4CA123, 2000);
    adsb.address_mapping_table = adsl::kAddressTableIcao;
    model::AircraftObservation skyblip = aircraft(0x001234, 500);
    skyblip.address_mapping_table = settings::kSkyblipAddressMappingTable;

    REQUIRE(relay.table.ingest(flarm, kUtcS, 0, kStation, relay.not_tracked, RelayMode::Normal));
    REQUIRE(relay.table.ingest(adsb, kUtcS, 0, kStation, relay.not_tracked, RelayMode::Normal,
                               "RYR123"));
    REQUIRE(relay.table.ingest(skyblip, kUtcS, 0, kStation, relay.not_tracked, RelayMode::Normal));

    uint32_t queries[4]{};
    const size_t query_count = relay.table.pending_callsign_queries(queries, 4);
    REQUIRE(query_count == 1);
    CHECK(queries[0] == ((uint32_t{adsl::kAddressTableFlarm} << 24) | 0xDDF99Fu));

    relay.table.mark_callsigns_queried(queries, query_count);
    CHECK(relay.table.pending_callsign_queries(queries, 4) == 0);

    ports::CallsignEntry resolved{};
    resolved.packed_id = (uint32_t{adsl::kAddressTableFlarm} << 24) | 0xDDF99Fu;
    std::strcpy(resolved.callsign, "F-CGLD");
    relay.table.apply_callsigns(&resolved, 1);

    adsl_edge::CallsignRecord batch[RelayTable::kCallsignBatchTargets]{};
    const int count = relay.table.select_callsign_batch(kUtcS, 300, kStation, batch,
                                                        RelayTable::kCallsignBatchTargets);
    REQUIRE(count == 2);
    CHECK(batch[0].address == 0xDDF99Fu);
    CHECK(std::strcmp(batch[0].callsign, "F-CGLD") == 0);
    CHECK(batch[1].address == 0x4CA123u);
    CHECK(std::strcmp(batch[1].callsign, "RYR123") == 0);

    CHECK(relay.table.select_callsign_batch(kUtcS + 59, 300, kStation, batch,
                                            RelayTable::kCallsignBatchTargets) == 0);

    uint8_t packet[RelayTable::kPacketBytes]{};
    REQUIRE(relay.table.encode_callsign_batch(batch, count, kStationAddress, packet) == Status::Ok);
    adsl_edge::CallsignRecord heard[RelayTable::kCallsignBatchTargets]{};
    adsl_edge::CallsignUplinkStatistics stats{};
    REQUIRE(adsl_edge::CallsignUplink{}.decode(packet, sizeof(packet), heard,
                                               RelayTable::kCallsignBatchTargets,
                                               stats) == wire::Status::Ok);
    REQUIRE(stats.targets == 2);
    CHECK(std::strcmp(heard[0].callsign, "F-CGLD") == 0);
    CHECK(std::strcmp(heard[1].callsign, "RYR123") == 0);
}

TEST_CASE("relay table: callsign batch repeats after 60 s and drops opted-out aircraft") {
    Relay relay;
    REQUIRE(relay.table.ingest(aircraft(0x111111, 1000), kUtcS, 0, kStation, relay.not_tracked,
                               RelayMode::Normal, "D-1111"));
    adsl_edge::CallsignRecord batch[RelayTable::kCallsignBatchTargets]{};
    REQUIRE(relay.table.select_callsign_batch(kUtcS, 0, kStation, batch,
                                              RelayTable::kCallsignBatchTargets) == 1);
    REQUIRE(relay.table.ingest(aircraft(0x111111, 1000), kUtcS + 60, 0, kStation, relay.not_tracked,
                               RelayMode::Normal, "D-1111"));
    CHECK(relay.table.select_callsign_batch(kUtcS + 60, 0, kStation, batch,
                                            RelayTable::kCallsignBatchTargets) == 1);

    block(relay.not_tracked, (uint32_t{adsl::kAddressTableFlarm} << 24) | 0x111111u);
    relay.table.drop_listed(relay.not_tracked);
    uint32_t queries[4]{};
    CHECK(relay.table.pending_callsign_queries(queries, 4) == 0);
    CHECK(relay.table.select_callsign_batch(kUtcS + 120, 0, kStation, batch,
                                            RelayTable::kCallsignBatchTargets) == 0);
}
