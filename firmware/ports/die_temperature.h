#ifndef SKYBLIP_PORTS_DIE_TEMPERATURE_H
#define SKYBLIP_PORTS_DIE_TEMPERATURE_H

#include <cstdint>

namespace skyblip::ports {

class DieTemperature {
   public:
    virtual ~DieTemperature() = default;

    virtual bool read(int16_t& die_dc) {
        (void)die_dc;
        return false;
    }
};

}

#endif
