#include "core/uplink/adsbfi_observation.h"

#include "core/flight/state.h"
#include "core/protocol/adsb_category.h"
#include "core/units/units.h"
#include "core/uplink/altitude.h"
#include "core/util/clamp.h"
#include "protocols/adsl/packet.h"

namespace skyblip::uplink {

namespace {

constexpr int32_t kMillisecondsPerDecisecond = 100;

uint8_t flight_state_of(const adsbfi::Record& record) {
    if (record.on_ground) return static_cast<uint8_t>(flight::FlightState::Ground);
    if (record.alt_baro_valid) return static_cast<uint8_t>(flight::FlightState::Airborne);
    return static_cast<uint8_t>(flight::FlightState::Unknown);
}

MillimetresPerSecond speed_of(int32_t speed_dkt) {
    return MillimetresPerSecond(
        static_cast<int32_t>(wire::divide_rounded<int64_t>(int64_t{speed_dkt} * kMetresPerNm, 36)));
}

}

int32_t adsbfi_fix_age_ms(const adsbfi::Record& record, uint32_t answered_utc_s,
                          int32_t answered_ms, uint32_t now_utc_s, int32_t now_ms) {
    const int64_t since_answer_ms =
        (int64_t{now_utc_s} - answered_utc_s) * kMillisecondsPerSecond + now_ms - answered_ms;
    return clamp_int32(since_answer_ms + int64_t{record.seen_pos_ds} * kMillisecondsPerDecisecond);
}

model::AircraftObservation observation_of(const adsbfi::Record& record, uint32_t answered_utc_s,
                                          int32_t answered_ms, int32_t geoid_separation_m,
                                          uint32_t now_utc_s, int32_t now_ms) {
    model::AircraftObservation out{};
    out.address = record.address;
    out.address_mapping_table =
        record.non_icao ? adsl::kAddressTableRandom : adsl::kAddressTableIcao;
    out.aircraft_category =
        protocol::adsb_emitter_to_adsl_category(record.emitter_type_code, record.emitter_category);
    out.flight_state = flight_state_of(record);
    out.source = model::Source::Adsb;
    out.received = events::Stamp{now_utc_s, static_cast<uint16_t>(now_ms), true};
    out.fix_age_ms = adsbfi_fix_age_ms(record, answered_utc_s, answered_ms, now_utc_s, now_ms);
    out.rssi_valid = false;
    out.position_valid = record.position_valid && record.seen_pos_valid;
    out.latitude_1e7 = record.latitude_1e7;
    out.longitude_1e7 = record.longitude_1e7;
    out.pressure_altitude_valid = record.alt_baro_valid;
    out.pressure_altitude_ft = record.alt_baro_ft;
    out.altitude_valid = record.alt_geom_valid || record.alt_baro_valid;
    if (record.alt_geom_valid)
        out.altitude_m = metres_of_feet(record.alt_geom_ft);
    else if (record.alt_baro_valid)
        out.altitude_m = ellipsoid_altitude_m(record.alt_baro_ft, geoid_separation_m);
    out.speed_valid = record.speed_valid && (record.track_valid || record.speed_dkt == 0);
    if (out.speed_valid) {
        out.speed_q = to_speed_q(speed_of(record.speed_dkt)).value;
        out.track_c9 = to_cordic9(CentiDegrees(record.track_ddeg * 10)).value;
    }
    out.climb_valid = record.climb_valid;
    if (record.climb_valid) {
        out.climb_e8 = to_climb_e8(to_mm_s(FeetPerMinute(record.climb_fpm))).value;
        out.climb_source =
            record.climb_geometric ? model::ClimbSource::Gnss : model::ClimbSource::Barometric;
    }
    return out;
}

}
