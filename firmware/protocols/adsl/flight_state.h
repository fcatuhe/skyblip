#ifndef SKYBLIP_PROTOCOLS_ADSL_FLIGHT_STATE_H
#define SKYBLIP_PROTOCOLS_ADSL_FLIGHT_STATE_H

#include <cstdint>

namespace skyblip::adsl {

enum class FlightState : uint8_t { Unknown = 0, Ground = 1, Airborne = 2 };

FlightState state_from(uint8_t code);

constexpr uint32_t kAirborneReportPeriodS = 1;
constexpr uint32_t kGroundReportPeriodS = 10;

constexpr uint32_t report_period_s(FlightState state) {
    return state == FlightState::Ground ? kGroundReportPeriodS : kAirborneReportPeriodS;
}

inline bool reduced_rate(uint8_t announced) { return state_from(announced) == FlightState::Ground; }

}

#endif
