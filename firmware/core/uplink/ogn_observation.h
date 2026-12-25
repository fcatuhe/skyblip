#ifndef SKYBLIP_CORE_UPLINK_OGN_OBSERVATION_H
#define SKYBLIP_CORE_UPLINK_OGN_OBSERVATION_H

#include <cstdint>

#include "core/model/aircraft.h"
#include "protocols/ogn_aprs/frame.h"

namespace skyblip::uplink {

uint8_t ogn_address_mapping_table(uint8_t ogn_address_type);

int32_t ogn_fix_age_ms(const ogn_aprs::Frame& frame, uint32_t now_utc_s, int32_t now_ms);

model::AircraftObservation observation_of(const ogn_aprs::Frame& frame, int32_t geoid_separation_m,
                                          uint32_t now_utc_s, int32_t now_ms);

}

#endif
