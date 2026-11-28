#ifndef SKYBLIP_CORE_POWER_BATTERY_H
#define SKYBLIP_CORE_POWER_BATTERY_H

#include <cstdint>

#include "core/events/sensor.h"
#include "core/power/cutoff.h"

namespace skyblip::power {

constexpr uint32_t kBatteryPeriodMs = 1000;

constexpr uint16_t kEmptyMv = kFlatMv;
constexpr uint16_t kFullMv = 4200;
constexpr uint16_t kImplausibleCeilingMv = 4700;

static_assert(kFullMv < kImplausibleCeilingMv, "a full cell is a reading the gauge believes");

constexpr bool plausible_mv(uint16_t divider_mv) {
    return divider_mv > kImplausibleFloorMv && divider_mv <= kImplausibleCeilingMv;
}

constexpr int16_t kCalibrationCeilingMv = 250;

uint16_t calibrated_mv(uint16_t raw_mv, int16_t offset_mv);
events::BatterySample calibrated(const events::BatterySample& raw, int16_t offset_mv);

uint8_t percent_from_mv(uint16_t cell_mv);

struct BatteryState {
    uint16_t cell_mv{0};
    uint16_t sample_mv{0};
    uint8_t percent{0};
    bool external_power{false};
    bool charging{false};
    bool charged{false};
    bool valid{false};
};

class Gauge {
   public:
    void apply(const events::BatterySample& sample);

    const BatteryState& state() const { return state_; }
    uint32_t refused() const { return refused_; }

   private:
    static constexpr int kWindowSamples = 3;

    uint16_t recent_[kWindowSamples]{};
    int seen_{0};
    uint32_t refused_{0};
    BatteryState state_{};
};

}

#endif
