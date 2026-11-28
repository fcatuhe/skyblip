#ifndef SKYBLIP_PORTS_INDICATOR_H
#define SKYBLIP_PORTS_INDICATOR_H

#include <cstdint>

#include "core/indication/colour.h"

namespace skyblip::ports {

class Indicator {
   public:
    virtual ~Indicator() = default;

    virtual void show(indication::Colour colour) { (void)colour; }

    virtual void park() {}
};

}

#endif
