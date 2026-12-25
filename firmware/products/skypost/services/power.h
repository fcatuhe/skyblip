#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_POWER_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_POWER_H

#include <cstdint>

#include "core/events/sensor.h"
#include "core/power/cutoff.h"
#include "core/power/pack.h"
#include "core/power/station_charge.h"
#include "ports/power_manager.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

struct PackFigures {
    const power::Pack& pack;
    uint16_t pack_mah;
    uint16_t draw_ma;
};

class PowerService {
   public:
    static constexpr uint32_t kReadPeriodMs = power::kBatteryPeriodMs;

    PowerService(ports::PowerManager& power_manager, const PackFigures& figures)
        : power_manager_(power_manager), figures_(figures) {}

    Status begin(uint32_t now_ms);
    void apply(const events::BarometerSample& sample);
    void tick(uint32_t now_ms);

    [[nodiscard]] bool switch_off();

    const PowerState& state() const { return state_; }
    bool may_write_settings() const {
        return !state_.battery_flat &&
               power::may_write(state_.level, false, power::DurableWrite::Settings);
    }
    bool may_update() const {
        return !state_.battery_flat && state_.read &&
               power::StationChargeGate::may_ota(state_.external_power, state_.percent_valid,
                                                 state_.percent);
    }

   private:
    bool read();
    void measure(const ports::PowerReading& reading);
    void command_charge(uint32_t now_ms);
    void forget_reading();

    ports::PowerManager& power_manager_;
    PackFigures figures_;
    power::StationChargeGate gate_{};
    power::CutoffMonitor cutoff_{power::kStationLadder};
    PowerState state_{};
    uint32_t read_ms_{0};
    uint32_t box_ms_{0};
    bool locked_out_{false};
    bool begun_{false};
    bool switched_off_{false};
};

}

#endif
