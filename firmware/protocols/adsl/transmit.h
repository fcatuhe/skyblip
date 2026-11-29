#ifndef SKYBLIP_PROTOCOLS_ADSL_TRANSMIT_H
#define SKYBLIP_PROTOCOLS_ADSL_TRANSMIT_H

#include <cstdint>

#include "protocols/adsl/flight_state.h"

namespace skyblip::adsl {

constexpr int kUplinkSlotStartMs = 200;
constexpr int kUplinkSlotEndMs = 450;
constexpr int kDirectStartMs = 450;
constexpr int kDirectEndMs = 1000;
constexpr uint32_t kAirTimeMs = 5;
constexpr int32_t kFixMaxAgeMs = 500;
constexpr uint32_t kStatusPeriodS = 20;

inline uint32_t period_s(bool airborne) {
    return report_period_s(airborne ? FlightState::Airborne : FlightState::Ground);
}

}

#endif
