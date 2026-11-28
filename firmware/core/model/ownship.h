#ifndef SKYBLIP_CORE_MODEL_OWNSHIP_H
#define SKYBLIP_CORE_MODEL_OWNSHIP_H

#include <cstdint>

#include "core/units/units.h"

namespace skyblip::model {
struct Ownship {
    bool fix_valid;
    bool utc_valid;
    bool pps_locked;
    bool climb_valid;
    int32_t latitude_1e7;
    int32_t longitude_1e7;
    int32_t altitude_hae_mm;
    bool altitude_hae_valid{true};
    int32_t altitude_msl_mm;
    int32_t pressure_altitude_mm;
    uint32_t pressure_altitude_at_ms;
    bool pressure_altitude_valid;
    int32_t climb_mm_s;
    uint32_t climb_at_ms;
    uint32_t climb_in_hand_ms;
    int32_t speed_mm_s;
    int32_t track_cdeg;
    bool speed_valid;
    bool track_valid;
    int16_t turn_cdps;
    uint32_t utc_s;
    uint16_t utc_ms;
    uint32_t fix_at_ms;
    bool fix_dated;
    uint32_t fix_in_hand_ms;
    uint16_t hdop_e2;
    uint16_t vdop_e2;
    bool geoid_measured;
    uint16_t prediction_residual_m;
    bool prediction_residual_valid;
    bool tx_settled;
    bool fix_acquired;
    uint8_t satellites;
    uint8_t aircraft_category;
    uint8_t flight_state;
};

inline bool velocity_valid(const Ownship& own) {
    return own.speed_valid &&
           (own.track_valid || to_speed_q(MillimetresPerSecond(own.speed_mm_s)).value == 0);
}

}

#endif
