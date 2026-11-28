#ifndef SKYBLIP_TEST_SUPPORT_RIG_MOVES_H
#define SKYBLIP_TEST_SUPPORT_RIG_MOVES_H

#include <cstdint>

#include "test/support/product_rig.h"

namespace skyblip {

inline void taxi(Rig& rig, uint32_t seconds) { rig.seconds(seconds, 0, 300); }
inline void fly(Rig& rig, uint32_t seconds) { rig.seconds(seconds, 50000, 800); }

}

#endif
