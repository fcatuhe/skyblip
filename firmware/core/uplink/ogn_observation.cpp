#include "core/uplink/ogn_observation.h"

#include "core/protocol/alptas.h"
#include "core/units/units.h"
#include "core/uplink/altitude.h"
#include "core/util/clamp.h"
#include "protocols/adsl/packet.h"

namespace skyblip::uplink {

namespace {
constexpr int32_t kSecondsPerDay = 86400;
}

uint8_t ogn_address_mapping_table(uint8_t ogn_address_type) {
    switch (ogn_address_type) {
        case ogn_aprs::kAddressTypeIcao: return adsl::kAddressTableIcao;
        case ogn_aprs::kAddressTypeFlarm: return adsl::kAddressTableFlarm;
        case ogn_aprs::kAddressTypeOgn: return adsl::kAddressTableOgnTracker;
        default: return adsl::kAddressTableRandom;
    }
}

int32_t ogn_fix_age_ms(const ogn_aprs::Frame& frame, uint32_t now_utc_s, int32_t now_ms) {
    const int32_t now_s = static_cast<int32_t>(now_utc_s % kSecondsPerDay);
    const int32_t fix_s = frame.hh * 3600 + frame.mm * 60 + frame.ss;
    int32_t age_s = now_s - fix_s;
    if (age_s >= kSecondsPerDay / 2) age_s -= kSecondsPerDay;
    if (age_s < -kSecondsPerDay / 2) age_s += kSecondsPerDay;
    return age_s * kMillisecondsPerSecond + now_ms;
}

model::AircraftObservation observation_of(const ogn_aprs::Frame& frame, int32_t geoid_separation_m,
                                          uint32_t now_utc_s, int32_t now_ms) {
    model::AircraftObservation out{};
    out.address = frame.address;
    out.address_mapping_table =
        frame.adsl_table_valid ? frame.adsl_table : ogn_address_mapping_table(frame.address_type);
    out.aircraft_category = protocol::alptas_type_to_adsl_category(frame.aircraft_type);
    out.source = model::Source::AdslUplink;
    out.received = events::Stamp{now_utc_s, static_cast<uint16_t>(now_ms), true};
    out.fix_age_ms = ogn_fix_age_ms(frame, now_utc_s, now_ms);
    out.rssi_valid = false;
    out.no_track = frame.no_track;
    out.stealth = frame.stealth;
    out.position_valid = true;
    out.latitude_1e7 = frame.latitude_1e7;
    out.longitude_1e7 = frame.longitude_1e7;
    out.altitude_valid = frame.altitude_valid;
    if (frame.altitude_valid)
        out.altitude_m = ellipsoid_altitude_m(frame.altitude_ft, geoid_separation_m);
    out.speed_valid = frame.speed_valid && (frame.track_valid || frame.speed_kt == 0);
    if (out.speed_valid) {
        out.speed_q = to_speed_q(to_mm_s(Knots(frame.speed_kt))).value;
        out.track_c9 = to_cordic9(CentiDegrees(frame.track_deg * 100)).value;
    }
    out.climb_valid = frame.climb_valid;
    if (frame.climb_valid) {
        out.climb_e8 = to_climb_e8(to_mm_s(FeetPerMinute(frame.climb_fpm))).value;
        out.climb_source = model::ClimbSource::Unknown;
    }
    out.turn_valid = frame.turn_valid;
    out.turn_cdps = clamp_int16(frame.turn_cdps);
    return out;
}

}
