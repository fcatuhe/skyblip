#ifndef SKYBLIP_BOARDS_MESHTRACKER_X1_PACK_H
#define SKYBLIP_BOARDS_MESHTRACKER_X1_PACK_H

#include "core/power/pack.h"

namespace skyblip::boards::meshtracker_x1 {

// TODO: fc 02dec26 one unit's run, D582 on build 3117, until a second X1 runs to cutoff (#119)
inline constexpr power::CurvePoint kDischargeCurve[] = {
    {3200, 0},  {3400, 1},  {3500, 2},  {3550, 3},  {3600, 4},  {3650, 8},   {3700, 17},
    {3750, 31}, {3800, 47}, {3850, 55}, {3900, 61}, {3950, 66}, {4000, 72},  {4050, 77},
    {4100, 81}, {4150, 86}, {4200, 91}, {4250, 95}, {4300, 99}, {4320, 100},
};

inline constexpr power::Pack kPack{kDischargeCurve, {3725, 3650}};

static_assert(power::fits(kPack),
              "the pack reads empty to full and warns, in order, before the boot lockout");

}

#endif
