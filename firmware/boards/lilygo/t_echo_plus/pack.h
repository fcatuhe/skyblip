#ifndef SKYBLIP_BOARDS_T_ECHO_PLUS_PACK_H
#define SKYBLIP_BOARDS_T_ECHO_PLUS_PACK_H

#include "core/power/pack.h"

namespace skyblip::boards::t_echo_plus {

// TODO: fc 02dec26 one unit's three runs, E68BD9, until a second T-Echo runs to cutoff (#119)
inline constexpr power::CurvePoint kTEchoCurve[] = {
    {3200, 0},  {3300, 1},  {3400, 2},  {3450, 3},  {3500, 4},  {3550, 7},
    {3600, 10}, {3650, 13}, {3700, 17}, {3750, 25}, {3800, 52}, {3850, 62},
    {3900, 69}, {3950, 77}, {4000, 84}, {4050, 89}, {4100, 95}, {4150, 100},
};

// TODO: fc 02dec26 one unit's run, 0B1B2C's second, until a second T-Echo Plus runs to cutoff
// (#119)
inline constexpr power::CurvePoint kTEchoPlusCurve[] = {
    {3200, 0},  {3300, 1},  {3350, 2},  {3400, 3},  {3450, 4},   {3500, 11}, {3550, 15},
    {3600, 21}, {3650, 26}, {3700, 30}, {3750, 34}, {3800, 41},  {3850, 53}, {3900, 61},
    {3950, 68}, {4000, 77}, {4050, 93}, {4100, 98}, {4130, 100},
};

inline constexpr power::Pack kTEchoPack{kTEchoCurve, {3725, 3600}};
inline constexpr power::Pack kTEchoPlusPack{kTEchoPlusCurve, {3600, 3500}};

static_assert(power::fits(kTEchoPack) && power::fits(kTEchoPlusPack),
              "each pack reads empty to full and warns, in order, before the boot lockout");

}

#endif
