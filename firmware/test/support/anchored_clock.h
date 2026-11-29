#ifndef SKYBLIP_TEST_SUPPORT_ANCHORED_CLOCK_H
#define SKYBLIP_TEST_SUPPORT_ANCHORED_CLOCK_H

#include "core/timing/slot.h"

namespace skyblip::timing {

inline ClockState anchored() { return ClockState{true, true, 0}; }

}

#endif
