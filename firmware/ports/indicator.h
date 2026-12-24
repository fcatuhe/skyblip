#ifndef SKYBLIP_PORTS_INDICATOR_H
#define SKYBLIP_PORTS_INDICATOR_H

#include <cstdint>

#include "core/indication/colour.h"

namespace skyblip::ports {

class Indicator {
   public:
    static constexpr uint16_t kFullPermille = 1000;

    virtual ~Indicator() = default;

    virtual void show(indication::Colour colour) { (void)colour; }
    virtual void set_duty_permille(uint16_t permille) { (void)permille; }

    virtual void park() {}
};

}

#endif
