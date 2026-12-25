#ifndef SKYBLIP_BOARDS_T_BEAM_SUPREME_PROFILE_H
#define SKYBLIP_BOARDS_T_BEAM_SUPREME_PROFILE_H

#include <cstdint>

#include "core/identity/variant.h"
#include "core/power/pack.h"
#include "core/power/station_charge.h"

namespace skyblip::boards::t_beam_supreme {

constexpr int kRadioSelect = 10;
constexpr int kRadioMosi = 11;
constexpr int kRadioClock = 12;
constexpr int kRadioMiso = 13;
constexpr int kRadioReset = 5;
constexpr int kRadioBusy = 4;
constexpr int kRadioDio1 = 1;

constexpr int kGnssRx = 9;
constexpr int kGnssTx = 8;
constexpr int kGnssPps = 6;
constexpr int kGnssWake = 7;

constexpr int kPowerSda = 42;
constexpr int kPowerScl = 41;
constexpr int kPowerIrq = 40;

constexpr int kSensorSda = 17;
constexpr int kSensorScl = 18;

constexpr int kButton = 0;

// TODO: fc 25dec26 a generic NMC 18650 curve, until a station's own cell runs to cutoff
inline constexpr power::CurvePoint kDischargeCurve[] = {
    {3200, 0},  {3300, 2},  {3400, 5},  {3450, 8},  {3500, 12}, {3550, 17},
    {3600, 23}, {3650, 32}, {3700, 43}, {3750, 53}, {3800, 61}, {3850, 68},
    {3900, 74}, {3950, 80}, {4000, 86}, {4050, 91}, {4100, 95}, {4200, 100},
};

inline constexpr power::Pack kPack{kDischargeCurve, power::kStationLadder};

static_assert(power::fits(kPack),
              "the cell reads empty to full and warns, in order, before the boot lockout");

struct BoardProfile {
    static constexpr const char* kName = "T-Beam Supreme";
    static constexpr identity::Variant kVariant = identity::Variant::Deck;
    static constexpr int8_t kRadioCeilingDbm = 22;
    static constexpr bool kHasFem = false;
    static constexpr bool kHasAxp2101 = true;
    static constexpr int kDisplayWidth = 64;
    static constexpr int kDisplayHeight = 128;
    static constexpr uint16_t kPackMah = 3000;
    // TODO: fc 25dec26 an estimate, until milestone 2 measures the draw
    static constexpr uint16_t kTypicalDrawMa = 140;
    static constexpr const power::Pack& kPack = t_beam_supreme::kPack;
};

}

#endif
