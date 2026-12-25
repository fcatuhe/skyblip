#include "core/power/station_charge.h"

#include <algorithm>

namespace skyblip::power {

namespace {

constexpr uint8_t kFullPercent = 100;

ChargeCondition station_condition(bool external_power, bool temperature_valid,
                                  int16_t temperature_dc) {
    const ChargeCondition condition =
        charge_condition(external_power, temperature_valid, temperature_dc);
    if (condition != ChargeCondition::Ok) return condition;
    if (temperature_dc < kStationChargeColdFloorDeciCelsius) return ChargeCondition::TooCold;
    if (temperature_dc > kStationChargeHotCeilingDeciCelsius) return ChargeCondition::TooHot;
    return ChargeCondition::Ok;
}

}

void StationChargeGate::apply(const events::BarometerSample& sample) {
    box_.reset();
    if (sample.temperature_valid) box_ = BoxTemperature{sample.temperature_dc, sample.at_ms};
}

StationChargeDecision StationChargeGate::decide(bool external_power, uint32_t now_ms) {
    if (box_ && now_ms - box_->at_ms > kStationTempStaleCeilingMs) box_.reset();
    const ChargeCondition condition = station_condition(external_power, box_.has_value(),
                                                        box_ ? box_->temperature_dc : int16_t{0});
    return {condition == ChargeCondition::Ok, condition};
}

bool StationChargeGate::may_ota(bool external_power, bool soc_valid, uint8_t soc_percent) {
    return external_power || (soc_valid && soc_percent >= kStationOtaBatteryFloorPercent);
}

std::optional<uint32_t> StationChargeGate::hours_left(uint8_t soc_percent, uint16_t pack_mah,
                                                      uint16_t draw_ma) {
    if (draw_ma == 0) return std::nullopt;
    const uint32_t percent = std::min(soc_percent, kFullPercent);
    return percent * pack_mah / (uint32_t{kFullPercent} * draw_ma);
}

}
