#ifndef SKYBLIP_HARDWARE_PLATFORM_HOST_POWER_MANAGER_H
#define SKYBLIP_HARDWARE_PLATFORM_HOST_POWER_MANAGER_H

#include <cstdint>

#include "ports/power_manager.h"

namespace skyblip::platform::host {

class PowerManager : public ports::PowerManager {
   public:
    Status begin() override {
        charge_enabled_ = false;
        begun_ = answers;
        return begun_ ? Status::Ok : Status::Down;
    }

    bool set_charge_enabled(bool enabled) override {
        if (!usable()) return false;
        charge_enabled_ = enabled;
        return true;
    }

    bool read(ports::PowerReading& out) override {
        out = {};
        if (!usable()) return false;
        out.valid = true;
        out.external_power = external_power;
        out.charging = external_power && cell_present && charge_enabled_;
        out.soc_valid = cell_present;
        out.battery_mv = cell_present ? battery_mv : 0;
        out.soc_percent = cell_present ? soc_percent : 0;
        return true;
    }

    bool power_off() override {
        if (!usable() || power_off_fails) return false;
        powered_off_ = true;
        return true;
    }

    bool charging_enabled() const override { return charge_enabled_; }
    bool powered_off() const { return powered_off_; }

    bool answers{true};
    bool power_off_fails{false};
    bool external_power{false};
    bool cell_present{true};
    uint16_t battery_mv{3800};
    uint8_t soc_percent{60};

   private:
    bool usable() const { return begun_ && answers && !powered_off_; }

    bool begun_{false};
    bool charge_enabled_{false};
    bool powered_off_{false};
};

}

#endif
