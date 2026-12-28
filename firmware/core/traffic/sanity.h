#ifndef SKYBLIP_CORE_TRAFFIC_SANITY_H
#define SKYBLIP_CORE_TRAFFIC_SANITY_H

#include <cstdint>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/traffic/limits.h"

namespace skyblip::traffic {

int32_t plausible_range_m(model::Source source);

enum class Plausibility : uint8_t { Believable, NoReference, TooFar };

Plausibility range_check(const model::Ownship& own, const model::AircraftObservation& observation,
                         int32_t& slant_m);

}

#endif
