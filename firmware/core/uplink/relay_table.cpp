#include "core/uplink/relay_table.h"

#include <algorithm>
#include <cstddef>

#include "core/flight/state.h"
#include "core/settings/address.h"
#include "core/units/units.h"
#include "protocols/adsl/uplink.h"
#include "protocols/common/geometry.h"

namespace skyblip::uplink {

namespace {

constexpr int32_t kCosineFloor = 64;

int64_t utc_ms(uint32_t utc_s, int32_t into_ms) {
    return int64_t{utc_s} * kMillisecondsPerSecond + into_ms;
}

bool relayable_age(int64_t age_ms) { return age_ms >= 0 && age_ms <= adsl::kUplinkRecordMaxAgeMs; }

int64_t distance_m(const StationPosition& station, const model::AircraftObservation& observation) {
    const wire::NorthEast offset =
        wire::north_east_m(station.latitude_1e7, station.longitude_1e7, observation.latitude_1e7,
                           observation.longitude_1e7);
    return wire::hypotenuse(offset.north_m, offset.east_m);
}

bool on_ground(const model::AircraftObservation& observation) {
    return observation.flight_state == static_cast<uint8_t>(flight::FlightState::Ground);
}

bool within_reach(const model::AircraftObservation& observation, const StationPosition& station,
                  RelayMode mode) {
    const RelayReach reach = reach_of(mode);
    if (distance_m(station, observation) > reach.radius_m) return false;
    if (!observation.altitude_valid) return on_ground(observation);
    return observation.altitude_m <= int64_t{station.altitude_m} + reach.ceiling_m;
}

bool withheld(const model::AircraftObservation& observation, const NotTrackedList& not_tracked) {
    return observation.no_track || observation.stealth ||
           not_tracked.blocked(observation.address_mapping_table, observation.address);
}

bool can_be_carried(const model::AircraftObservation& observation) {
    return observation.address != 0 && observation.position_valid && observation.speed_valid;
}

model::AircraftObservation carried(const model::AircraftObservation& observation, int32_t age_ms) {
    model::AircraftObservation out = observation;
    out.fix_age_ms = age_ms;
    const int64_t travel =
        int64_t{to_mm_s(QuarterMetresPerSecond(observation.speed_q)).value} * age_ms;
    const int16_t heading = to_angle16(Cordic9(observation.track_c9));
    constexpr int64_t kScale = wire::kTrigOne * wire::kMicrometresPerE7;
    const int64_t north = wire::divide_rounded(travel * wire::cosine(heading), kScale);
    const int64_t east = wire::divide_rounded(travel * wire::sine(heading), kScale);
    const int64_t latitude_cosine = std::max<int64_t>(
        wire::cosine(wire::latitude_angle16(observation.latitude_1e7)), kCosineFloor);
    out.latitude_1e7 = static_cast<int32_t>(observation.latitude_1e7 + north);
    out.longitude_1e7 = wire::wrapped_longitude_1e7(
        observation.longitude_1e7 + wire::divide_rounded(east * wire::kTrigOne, latitude_cosine));
    if (observation.altitude_valid && observation.climb_valid) {
        const int64_t rise_um =
            int64_t{to_mm_s(EighthMetresPerSecond(observation.climb_e8)).value} * age_ms;
        out.altitude_m += static_cast<int32_t>(wire::divide_rounded<int64_t>(
            rise_um, int64_t{kMillimetresPerMetre} * kMillisecondsPerSecond));
    }
    return out;
}

}

bool RelayTable::ingest(const model::AircraftObservation& observation, uint32_t now_utc_s,
                        int32_t now_ms, const StationPosition& station,
                        const NotTrackedList& not_tracked, RelayMode mode) {
    const int64_t instant_ms = utc_ms(now_utc_s, now_ms);
    prune(instant_ms);
    Entry* entry = find(observation);
    if (withheld(observation, not_tracked)) {
        if (entry != nullptr) *entry = Entry{};
        return false;
    }
    if (!can_be_carried(observation) || !relayable_age(observation.fix_age_ms) ||
        !within_reach(observation, station, mode))
        return false;

    const int64_t fix_ms = instant_ms - observation.fix_age_ms;
    if (entry != nullptr && entry->fix_ms >= fix_ms) return false;
    if (entry == nullptr) entry = room_for(observation, station);
    if (entry == nullptr) return false;
    entry->observation = observation;
    entry->fix_ms = fix_ms;
    entry->used = true;
    return true;
}

int RelayTable::select_batch(uint32_t tx_utc_s, int32_t tx_ms, const StationPosition& station,
                             model::AircraftObservation* out, int max_count) {
    struct Candidate {
        Entry* entry;
        int64_t distance_m;
    };
    const int64_t instant_ms = utc_ms(tx_utc_s, tx_ms);
    prune(instant_ms);

    std::array<Candidate, kCapacity> due{};
    int due_count = 0;
    for (Entry& entry : entries_) {
        const int64_t since_sent_ms = instant_ms - entry.sent_ms;
        const bool rested = !entry.sent || since_sent_ms < 0 || since_sent_ms >= kResendPeriodMs;
        if (entry.used && rested)
            due[static_cast<size_t>(due_count++)] = {&entry,
                                                     distance_m(station, entry.observation)};
    }
    const int count = std::min({due_count, std::max(max_count, 0), kBatchTargets});
    std::partial_sort(due.begin(), due.begin() + count, due.begin() + due_count,
                      [](const Candidate& a, const Candidate& b) {
                          if (a.entry->sent != b.entry->sent) return !a.entry->sent;
                          if (a.entry->sent && a.entry->sent_ms != b.entry->sent_ms)
                              return a.entry->sent_ms < b.entry->sent_ms;
                          return a.distance_m < b.distance_m;
                      });
    for (int i = 0; i < count; i++) {
        Entry& entry = *due[static_cast<size_t>(i)].entry;
        out[i] = carried(entry.observation, static_cast<int32_t>(instant_ms - entry.fix_ms));
        entry.sent = true;
        entry.sent_ms = instant_ms;
    }
    return count;
}

Status RelayTable::encode_batch(const model::AircraftObservation* targets, int count,
                                uint32_t tx_utc_s, int32_t tx_ms, uint32_t station_address,
                                uint8_t out_packet[kPacketBytes]) const {
    if (count <= 0) return Status::Empty;
    if (count > kBatchTargets) return Status::Full;
    const bool current = std::all_of(targets, targets + count, [](const auto& target) {
        return relayable_age(target.fix_age_ms);
    });
    if (!current) return Status::Stale;
    return uplink_.encode(targets, count, tx_utc_s, tx_ms, station_address,
                          settings::kSkyblipAddressMappingTable, out_packet);
}

void RelayTable::drop_aged(uint32_t now_utc_s, int32_t now_ms) { prune(utc_ms(now_utc_s, now_ms)); }

void RelayTable::drop_listed(const NotTrackedList& not_tracked) {
    for (Entry& entry : entries_)
        if (entry.used && withheld(entry.observation, not_tracked)) entry = Entry{};
}

int RelayTable::size() const {
    return static_cast<int>(std::count_if(entries_.begin(), entries_.end(),
                                          [](const Entry& entry) { return entry.used; }));
}

RelayTable::Entry* RelayTable::find(const model::AircraftObservation& observation) {
    for (Entry& entry : entries_) {
        if (entry.used && entry.observation.address == observation.address &&
            entry.observation.address_mapping_table == observation.address_mapping_table)
            return &entry;
    }
    return nullptr;
}

RelayTable::Entry* RelayTable::room_for(const model::AircraftObservation& observation,
                                        const StationPosition& station) {
    Entry* farthest = nullptr;
    int64_t farthest_m = distance_m(station, observation);
    for (Entry& entry : entries_) {
        if (!entry.used) return &entry;
        const int64_t away_m = distance_m(station, entry.observation);
        if (away_m > farthest_m) {
            farthest = &entry;
            farthest_m = away_m;
        }
    }
    if (farthest != nullptr) *farthest = Entry{};
    return farthest;
}

void RelayTable::prune(int64_t now_ms) {
    for (Entry& entry : entries_)
        if (entry.used && !relayable_age(now_ms - entry.fix_ms)) entry = Entry{};
}

}
