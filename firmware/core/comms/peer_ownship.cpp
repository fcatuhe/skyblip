#include "core/comms/peer_ownship.h"

#include "core/flight/state.h"
#include "core/units/units.h"

namespace skyblip::comms {

void PeerOwnship::observe(const PeerHealth& health, uint32_t now_ms) {
    const bool peer_owns_utc = health.utc_valid && health.utc_source != UtcSource::Go;
    if (!peer_owns_utc) has_utc_ = false;
    if (!health.position) {
        has_position_ = false;
        return;
    }

    const BravoPosition& position = *health.position;
    heard_ms_ = now_ms;
    reported_age_ms_ = position.age_ms;
    has_position_ = true;

    model::Ownship next{};
    next.fix_valid = true;
    next.latitude_1e7 = position.latitude_1e7;
    next.longitude_1e7 = position.longitude_1e7;
    next.fix_at_ms = now_ms - position.age_ms;
    next.altitude_hae_valid = position.altitude_m.has_value();
    next.altitude_hae_mm =
        position.altitude_m ? static_cast<int32_t>(*position.altitude_m) * 1000 : 0;
    next.altitude_msl_mm = position.altitude_msl_m
                               ? static_cast<int32_t>(*position.altitude_msl_m) * 1000
                               : next.altitude_hae_mm;
    next.speed_valid = position.speed_q.has_value();
    next.track_valid = position.speed_q.has_value();
    next.speed_mm_s =
        position.speed_q ? to_mm_s(QuarterMetresPerSecond(*position.speed_q)).value : 0;
    next.track_cdeg = to_centi_degrees(Cordic9(position.track_c9)).value;
    next.satellites = health.satellites.value_or(0);
    next.hdop_e2 = position.hdop_e2.value_or(0);
    next.vdop_e2 = position.vdop_e2.value_or(0);
    next.flight_state =
        position.flight_state.value_or(static_cast<uint8_t>(flight::FlightState::Unknown));

    if (position.utc_s && *position.utc_s != 0 && peer_owns_utc) {
        next.utc_valid = true;
        next.utc_s = *position.utc_s;
        next.utc_ms = 0;
        has_utc_ = true;
        utc_s_ = *position.utc_s;
        utc_opened_ms_ = next.fix_at_ms;
    }
    peer_ = next;
}

void PeerOwnship::clear() {
    has_position_ = false;
    has_utc_ = false;
    peer_ = model::Ownship{};
}

bool PeerOwnship::fresh(uint32_t now_ms) const {
    if (!has_position_) return false;
    const uint32_t since_heard_ms = now_ms - heard_ms_;
    if (since_heard_ms > kHealthMaxAgeMs) return false;
    return static_cast<uint64_t>(reported_age_ms_) + since_heard_ms <= kPositionMaxAgeMs;
}

std::optional<timing::UtcReference> PeerOwnship::utc_reference(uint32_t now_ms) const {
    if (!has_utc_ || utc_s_ == 0) return std::nullopt;
    const timing::UtcReference reference{utc_s_, utc_opened_ms_};
    if (timing::reference_age_ms(reference, now_ms) > kUtcMaxAgeMs) return std::nullopt;
    return reference;
}

ResolvedOwnship PeerOwnship::resolve(const model::Ownship& own, uint32_t now_ms) const {
    if (own.fix_valid) return {OwnshipSource::Own, own};
    if (!fresh(now_ms)) return {OwnshipSource::None, own};
    model::Ownship resolved = peer_;
    resolved.pressure_altitude_valid = own.pressure_altitude_valid;
    resolved.pressure_altitude_mm = own.pressure_altitude_mm;
    resolved.pressure_altitude_at_ms = own.pressure_altitude_at_ms;
    resolved.climb_valid = own.climb_valid;
    resolved.climb_mm_s = own.climb_mm_s;
    resolved.climb_at_ms = own.climb_at_ms;
    resolved.climb_in_hand_ms = own.climb_in_hand_ms;
    resolved.turn_cdps = own.turn_cdps;
    resolved.aircraft_category = own.aircraft_category;
    if (!resolved.utc_valid && own.utc_valid) {
        resolved.utc_valid = true;
        resolved.utc_s = own.utc_s;
        resolved.utc_ms = own.utc_ms;
    }
    return {OwnshipSource::Peer, resolved};
}

}
