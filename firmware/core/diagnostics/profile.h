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

constexpr bool lists_mode_s(Type type) {
    switch (type) {
        case Type::Boot:
        case Type::Config:
        case Type::Power:
        case Type::Gap:
        case Type::End:
        case Type::Flight:
        case Type::Receiver:
        case Type::Reception:
        case Type::Framing:
        case Type::Screening:
        case Type::Level: return true;
        case Type::None:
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
        case Type::Duty:
        case Type::Switch:
        case Type::Loop:
        case Type::Adsb:
        case Type::PanelRegister:
        case Type::PanelLoad:
        case Type::PanelCrc:
        case Type::PanelVariant:
        case Type::ScreenTest:
        case Type::Drain: return false;
    }
    return false;
}

constexpr bool lists_paced(Type type) {
    switch (type) {
        case Type::Boot:
        case Type::Config:
        case Type::Power:
        case Type::Duty:
        case Type::Gap:
        case Type::End: return true;
        case Type::None:
        case Type::Gnss:
        case Type::Pps:
        case Type::Burst:
        case Type::Dwell:
        case Type::Flight:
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
        case Type::Receiver:
        case Type::Reception:
        case Type::Framing:
        case Type::Screening:
        case Type::Drain:
        case Type::PanelRegister:
        case Type::PanelLoad:
        case Type::PanelCrc:
        case Type::PanelVariant:
        case Type::ScreenTest:
        case Type::Level: return false;
    }
    return false;
}

constexpr bool lists_screen(Type type) {
    switch (type) {
        case Type::Boot:
        case Type::Config:
        case Type::Power:
        case Type::Gap:
        case Type::End:
        case Type::PanelRegister:
        case Type::PanelLoad:
        case Type::PanelCrc:
        case Type::PanelVariant:
        case Type::ScreenTest: return true;
        case Type::None:
        case Type::Gnss:
        case Type::Pps:
        case Type::Burst:
        case Type::Dwell:
        case Type::Flight:
        case Type::Barometer:
        case Type::Motion:
        case Type::Contact:
        case Type::Link:
        case Type::Traffic:
        case Type::Write:
        case Type::Screen:
        case Type::Duty:
        case Type::Switch:
        case Type::Loop:
        case Type::Adsb:
        case Type::Receiver:
        case Type::Reception:
        case Type::Framing:
        case Type::Screening:
        case Type::Drain:
        case Type::Level: return false;
    }
    return false;
}

constexpr bool lists(Profile profile, Type type) {
    switch (profile) {
        case Profile::Full: return type != Type::None && type != Type::Level;
        case Profile::ModeS: return lists_mode_s(type);
        case Profile::Screen: return lists_screen(type);
        case Profile::PowerRun:
        case Profile::FlightRun: return lists_paced(type);
    }
    return false;
}

constexpr bool recurs(Type type) {
    return type != Type::None && type != Type::Boot && type != Type::Config && type != Type::Gap &&
           type != Type::End;
}

}

#endif
