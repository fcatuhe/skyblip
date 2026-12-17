#ifndef SKYBLIP_CORE_DIAGNOSTICS_PROFILE_H
#define SKYBLIP_CORE_DIAGNOSTICS_PROFILE_H

#include <cstdint>

#include "core/diagnostics/payload.h"
#include "core/diagnostics/record.h"

namespace skyblip::diagnostics {

constexpr bool paced(Profile profile) { return profile != Profile::Full; }

constexpr bool simulates_flight(Profile profile) { return profile == Profile::FlightRun; }

constexpr uint32_t kPowerRunRecordPeriodMs = 30000;
static_assert(kPowerRunRecordPeriodMs <= kDutyPeriodCeilingMs,
              "two Duty records this far apart cannot be subtracted");

constexpr uint32_t kPowerRunRecordsPerPass = 2;

constexpr uint32_t kModeSContextPeriodMs = 10000;

constexpr uint8_t profile_bit(Profile profile) {
    switch (profile) {
        case Profile::Full: return 1u << 0;
        case Profile::PowerRun:
        case Profile::FlightRun: return 1u << 1;
        case Profile::ModeS: return 1u << 2;
        case Profile::Screen: return 1u << 3;
    }
    return 0;
}

constexpr uint8_t profiles_of(Type type) {
    constexpr uint8_t full = profile_bit(Profile::Full);
    constexpr uint8_t run = profile_bit(Profile::PowerRun);
    constexpr uint8_t mode_s = profile_bit(Profile::ModeS);
    constexpr uint8_t screen = profile_bit(Profile::Screen);
    constexpr uint8_t all = full | run | mode_s | screen;

    switch (type) {
        case Type::None: return 0;
        case Type::Boot:
        case Type::Config:
        case Type::Power:
        case Type::Gap:
        case Type::End: return all;
        case Type::Duty: return full | run;
        case Type::Flight:
        case Type::Receiver:
        case Type::Reception:
        case Type::Framing:
        case Type::Screening: return full | mode_s;
        case Type::Level: return mode_s;
        case Type::PanelRegister:
        case Type::PanelLoad:
        case Type::PanelCrc:
        case Type::PanelVariant:
        case Type::ScreenTest: return full | screen;
        case Type::Gnss:
        case Type::Pps:
        case Type::Burst:
        case Type::Dwell:
        case Type::Barometer:
        case Type::Motion:
        case Type::Contact:
        case Type::Link:
        case Type::Traffic:
        case Type::Write:
        case Type::Screen:
        case Type::Switch:
        case Type::Loop:
        case Type::Adsb:
        case Type::Drain: return full;
    }
    return 0;
}

constexpr bool lists(Profile profile, Type type) {
    return (profiles_of(type) & profile_bit(profile)) != 0;
}

constexpr bool recurs(Type type) {
    return type != Type::None && type != Type::Boot && type != Type::Config && type != Type::Gap &&
           type != Type::End;
}

}

#endif
