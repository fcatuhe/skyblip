#ifndef SKYBLIP_CORE_POWER_PACK_H
#define SKYBLIP_CORE_POWER_PACK_H

#include "core/power/battery.h"
#include "core/power/cutoff.h"
#include "core/power/wake.h"

namespace skyblip::power {

struct Pack {
    DischargeCurve curve;
    Ladder ladder;
};

constexpr bool fits(const Pack& pack) {
    return spans_empty_to_full(pack.curve) && climbs_in_order(pack.ladder) &&
           kBootLockoutMv < pack.ladder.critical_mv;
}

}

#endif
