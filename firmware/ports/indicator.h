#ifndef SKYBLIP_PORTS_INDICATOR_H
#define SKYBLIP_PORTS_INDICATOR_H

#include <cstdint>

#include "core/indication/colour.h"

namespace skyblip::ports {

class Indicator {
   public:
    static constexpr uint16_t kFullPermille = 1000;

    virtual ~Indicator() = default;

    virtual void show(indication::Colour colour, uint16_t duty_permille = kFullPermille) {
        (void)colour;
        (void)duty_permille;
    }

    virtual void park() {}
};

}

#endif
