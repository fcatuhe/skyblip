#ifndef SKYBLIP_CORE_UPLINK_ADSBFI_OBSERVATION_H
#define SKYBLIP_CORE_UPLINK_ADSBFI_OBSERVATION_H

#include <cstdint>

#include "core/model/aircraft.h"
#include "protocols/adsbfi/frame.h"

namespace skyblip::uplink {

int32_t adsbfi_fix_age_ms(const adsbfi::Record& record, uint32_t answered_utc_s,
                          int32_t answered_ms, uint32_t now_utc_s, int32_t now_ms);

model::AircraftObservation observation_of(const adsbfi::Record& record, uint32_t answered_utc_s,
                                          int32_t answered_ms, int32_t geoid_separation_m,
                                          uint32_t now_utc_s, int32_t now_ms);

}

#endif
