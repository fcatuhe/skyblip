#ifndef SKYBLIP_CORE_FLIGHT_EXTRAPOLATE_H
#define SKYBLIP_CORE_FLIGHT_EXTRAPOLATE_H

#include <cstdint>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"

namespace skyblip::flight {

constexpr int32_t kExtrapolationCeilingMs = 1500;

struct Prediction {
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    int32_t altitude_hae_mm{0};
    int32_t altitude_msl_mm{0};
    int32_t track_cdeg{0};
    bool valid{false};
};

Prediction extrapolate(const model::Ownship& own, int32_t elapsed_ms);

Prediction extrapolate(const model::AircraftObservation& observation, int32_t elapsed_ms);

model::Ownship carried_to(const model::Ownship& own, uint32_t now_ms);
model::AircraftObservation carried_to(const model::AircraftObservation& observation,
                                      uint32_t now_ms);

uint32_t prediction_residual_m(const Prediction& predicted, int32_t latitude_1e7,
                               int32_t longitude_1e7, int32_t altitude_hae_mm);

bool relative_north_east_up(const model::Ownship& own, const model::AircraftObservation& target,
                            int32_t& north_m, int32_t& east_m, int32_t& up_m, bool& up_valid);

bool gnss_relative_altitude_m(const model::Ownship& own, const model::AircraftObservation& target,
                              int32_t& up_m);
bool pressure_relative_altitude_m(const model::Ownship& own,
                                  const model::AircraftObservation& target, int32_t& up_m);

}

#endif
