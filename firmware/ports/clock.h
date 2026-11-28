#ifndef SKYBLIP_PORTS_CLOCK_H
#define SKYBLIP_PORTS_CLOCK_H

#include <cstdint>

namespace skyblip::ports {

class Clock {
   public:
    virtual ~Clock() = default;
    virtual uint32_t milliseconds() const = 0;
    virtual uint64_t microseconds() const = 0;
};

}

#endif
