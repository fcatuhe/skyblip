#ifndef SKYBLIP_CORE_POWER_BATTERY_H
#define SKYBLIP_CORE_POWER_BATTERY_H

#include <cstddef>
#include <cstdint>
#include <span>

#include "core/events/sensor.h"
#include "core/power/cutoff.h"

namespace skyblip::power {

constexpr uint32_t kBatteryPeriodMs = 1000;

constexpr uint16_t kEmptyMv = kFlatMv;
constexpr uint16_t kImplausibleCeilingMv = 4700;

constexpr bool plausible_mv(uint16_t divider_mv) {
    return divider_mv > kImplausibleFloorMv && divider_mv <= kImplausibleCeilingMv;
}

struct CurvePoint {
    uint16_t cell_mv;
    uint8_t percent;
};

using DischargeCurve = std::span<const CurvePoint>;

constexpr bool spans_empty_to_full(DischargeCurve curve) {
    if (curve.size() < 2) return false;
    if (curve.front().cell_mv != kEmptyMv || curve.front().percent != 0) return false;
    if (curve.back().percent != 100 || !plausible_mv(curve.back().cell_mv)) return false;
    for (size_t i = 1; i < curve.size(); i++) {
        if (curve[i].cell_mv <= curve[i - 1].cell_mv) return false;
        if (curve[i].percent < curve[i - 1].percent) return false;
    }
    return true;
}

constexpr int16_t kCalibrationCeilingMv = 250;

uint16_t calibrated_mv(uint16_t raw_mv, int16_t offset_mv);
events::BatterySample calibrated(const events::BatterySample& raw, int16_t offset_mv);

uint8_t percent_from_mv(DischargeCurve curve, uint16_t cell_mv);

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
    explicit Gauge(DischargeCurve curve) : curve_(curve) {}

    void apply(const events::BatterySample& sample);

    const BatteryState& state() const { return state_; }
    uint32_t refused() const { return refused_; }

   private:
    static constexpr int kWindowSamples = 3;

    DischargeCurve curve_;
    uint16_t recent_[kWindowSamples]{};
    int seen_{0};
    uint32_t refused_{0};
    BatteryState state_{};
};

}

#endif
