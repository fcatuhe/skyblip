#ifndef SKYBLIP_CORE_FLIGHT_TURN_H
#define SKYBLIP_CORE_FLIGHT_TURN_H

#include <cstdint>

#include "core/units/units.h"

namespace skyblip::flight {

constexpr int32_t kTrackC9Turn = 512;
constexpr uint16_t kTrackC9Mask = 0x1FF;
constexpr uint32_t kTurnWindowMs = 1000;

int16_t track_delta_c9(uint16_t track_c9, uint16_t reference_track_c9);

int32_t track_delta_cdeg(CentiDegrees track, CentiDegrees reference_track);
int32_t turn_rate_cdps(CentiDegrees track, CentiDegrees reference_track, uint32_t elapsed_ms);

int16_t turn_rate_dps(uint16_t track_c9, uint16_t reference_track_c9, uint32_t elapsed_ms);

}

#endif
