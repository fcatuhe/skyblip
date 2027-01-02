#ifndef SKYBLIP_CORE_TRAFFIC_LEASE_H
#define SKYBLIP_CORE_TRAFFIC_LEASE_H

#include <cstdint>

#include "core/flight/state.h"
#include "core/model/aircraft.h"
#include "core/traffic/alarm.h"
#include "core/units/units.h"

namespace skyblip::traffic {

constexpr uint32_t kTargetForgetReports = 6;
constexpr int32_t kReceptionAheadCeilingS = 2;
constexpr uint32_t kAirborneTargetForgetS = kTargetForgetReports * adsl::kAirborneReportPeriodS;
constexpr uint32_t kGroundTargetForgetS = kTargetForgetReports * adsl::kGroundReportPeriodS;

inline uint32_t age_s(uint32_t heard_s, uint32_t now_s) {
    const int32_t age = static_cast<int32_t>(now_s - heard_s);
    if (age >= 0) return static_cast<uint32_t>(age);
    return age >= -kReceptionAheadCeilingS ? 0u : UINT32_MAX;
}

inline uint32_t report_period_s(const model::AircraftObservation& observation) {
    return adsl::report_period_s(flight::state_from(observation.flight_state));
}

inline uint32_t forget_s(const model::AircraftObservation& observation) {
    return kTargetForgetReports * report_period_s(observation);
}

inline uint32_t forget_ms(const model::AircraftObservation& observation) {
    return forget_s(observation) * kMillisecondsPerSecond;
}

inline bool lease_expired(const model::AircraftObservation& observation, uint32_t now_ms) {
    return static_cast<int32_t>(now_ms - observation.at_ms) >
           static_cast<int32_t>(forget_ms(observation));
}

inline uint32_t direct_preferred_max_age_s(const model::AircraftObservation& observation) {
    const uint32_t alert_s = kAlertMaxAgeMs / kMillisecondsPerSecond;
    const uint32_t period_s = report_period_s(observation);
    return period_s > alert_s ? period_s : alert_s;
}

inline uint32_t reception_key(const model::AircraftObservation& observation) {
    return observation.received.at_s * kMillisecondsPerSecond + observation.received.into_ms;
}

template <class Slots, class Protected>
auto* find_or_allocate_slot(Slots& slots, const model::AircraftObservation& target, uint32_t now_ms,
                            Protected is_protected) {
    using Slot = typename Slots::value_type;
    Slot* free_slot = nullptr;
    Slot* oldest = nullptr;
    for (Slot& candidate : slots) {
        if (candidate.used && candidate.address == target.address &&
            candidate.address_mapping_table == target.address_mapping_table)
            return &candidate;
        if (!candidate.used) {
            if (free_slot == nullptr) free_slot = &candidate;
            continue;
        }
        if (is_protected(candidate)) continue;
        if (oldest == nullptr || static_cast<int32_t>(now_ms - candidate.seen_ms) >
                                     static_cast<int32_t>(now_ms - oldest->seen_ms))
            oldest = &candidate;
    }
    Slot* slot = free_slot != nullptr ? free_slot : oldest;
    if (slot == nullptr) return static_cast<Slot*>(nullptr);
    *slot = Slot{};
    slot->used = true;
    slot->address = target.address;
    slot->address_mapping_table = target.address_mapping_table;
    slot->seen_ms = target.at_ms;
    return slot;
}

}

#endif
