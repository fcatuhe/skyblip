#ifndef SKYBLIP_CORE_POWER_RETAINED_H
#define SKYBLIP_CORE_POWER_RETAINED_H

#include <cstdint>

#include "core/power/wake.h"

namespace skyblip::power {

// INFO: fc 28nov26 the one byte GPREGRET2 keeps through SYSTEM OFF and a reset: README.md
struct Retained {
    CellOnGlass cell_on_glass{CellOnGlass::None};
    bool went_dark_flat{false};
    Underway underway{Underway::Running};
};

uint8_t encode(const Retained& retained);
Retained decode(uint8_t byte);

}  // namespace skyblip::power

#endif
