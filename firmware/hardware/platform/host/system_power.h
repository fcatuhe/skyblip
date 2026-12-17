#ifndef SKYBLIP_HARDWARE_PLATFORM_HOST_SYSTEM_POWER_H
#define SKYBLIP_HARDWARE_PLATFORM_HOST_SYSTEM_POWER_H

#include "core/power/reset_reason.h"
#include "core/power/shutdown.h"
#include "core/power/wake.h"

namespace skyblip::platform::host {

class SystemPower : private power::PowerDownSink {
   public:
    power::ResetCause reset_causes() const { return causes; }

    void system_off(power::Switch power_switch) {
        off_switch = power_switch;
        performed_count = 0;
        power::power_down(*this);
        system_offs++;
    }

    void restart(power::Underway underway) {
        retained_underway = underway;
        restarts++;
    }

    bool take_supply_warning() {
        if (!supply_warning) return false;
        supply_warning = false;
        return true;
    }

    bool take_external_power_rose() {
        const bool rose = external_power_rose;
        external_power_rose = false;
        return rose;
    }

    power::CellOnGlass cell_on_glass() const { return retained_cell_on_glass; }
    void set_cell_on_glass(power::CellOnGlass word) { retained_cell_on_glass = word; }
    bool went_dark_flat() const { return retained_went_dark_flat; }
    void set_went_dark_flat(bool flat) { retained_went_dark_flat = flat; }
    power::Underway underway() const { return retained_underway; }
    void set_underway(power::Underway underway) { retained_underway = underway; }

    int order_of(power::PowerDownStep step) const {
        for (int i = 0; i < performed_count; i++)
            if (performed_steps[i] == step) return i;
        return -1;
    }

    power::ResetCause causes{power::ResetCause::PowerOn};
    bool supply_warning{false};
    bool external_power_rose{false};
    power::CellOnGlass retained_cell_on_glass{power::CellOnGlass::None};
    bool retained_went_dark_flat{false};
    power::Underway retained_underway{power::Underway::Running};
    int system_offs{0};
    power::Switch off_switch{power::Switch::Button};
    int restarts{0};
    power::PowerDownStep performed_steps[power::kPowerDownStepCount]{};
    int performed_count{0};

   private:
    void perform(power::PowerDownStep step) override {
        if (performed_count < power::kPowerDownStepCount) performed_steps[performed_count++] = step;
    }
};

}

#endif
