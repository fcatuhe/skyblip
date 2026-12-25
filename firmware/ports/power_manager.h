#ifndef SKYBLIP_PORTS_POWER_MANAGER_H
#define SKYBLIP_PORTS_POWER_MANAGER_H

#include <cstdint>

#include "core/util/result.h"

namespace skyblip::ports {

struct PowerReading {
    bool valid{false};
    bool external_power{false};
    bool charging{false};
    bool soc_valid{false};
    uint16_t battery_mv{0};
    uint8_t soc_percent{0};
};

class PowerManager {
   public:
    virtual ~PowerManager() = default;

    virtual Status begin() = 0;
    [[nodiscard]] virtual bool set_charge_enabled(bool enabled) = 0;
    virtual bool read(PowerReading& out) = 0;
    [[nodiscard]] virtual bool power_off() = 0;
    virtual bool charging_enabled() const = 0;
};

}

#endif
