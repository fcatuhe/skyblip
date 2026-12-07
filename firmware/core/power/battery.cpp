#include "core/power/battery.h"

#include <algorithm>

#include "core/events/sensor.h"

namespace skyblip::power {

namespace {

uint16_t median_of(uint16_t first, uint16_t second, uint16_t third) {
    if (first > second) {
        const uint16_t swap = first;
        first = second;
        second = swap;
    }
    if (second > third) second = third > first ? third : first;
    return second;
}

}

uint16_t calibrated_mv(uint16_t raw_mv, int16_t offset_mv) {
    const int32_t trimmed = static_cast<int32_t>(raw_mv) + offset_mv;
    if (trimmed < 0) return 0;
    if (trimmed > 0xFFFF) return 0xFFFF;
    return static_cast<uint16_t>(trimmed);
}

events::BatterySample calibrated(const events::BatterySample& raw, int16_t offset_mv) {
    events::BatterySample out = raw;
    out.divider_mv = calibrated_mv(raw.divider_mv, offset_mv);
    return out;
}

uint8_t percent_from_mv(DischargeCurve curve, uint16_t cell_mv) {
    if (cell_mv <= curve.front().cell_mv) return curve.front().percent;
    for (size_t i = 1; i < curve.size(); i++) {
        if (cell_mv > curve[i].cell_mv) continue;
        const CurvePoint& low = curve[i - 1];
        const CurvePoint& high = curve[i];
        const int32_t span_mv = high.cell_mv - low.cell_mv;
        const int32_t span_percent = high.percent - low.percent;
        const int32_t into = cell_mv - low.cell_mv;
        return static_cast<uint8_t>(low.percent + (into * span_percent + span_mv / 2) / span_mv);
    }
    return curve.back().percent;
}

void Gauge::apply(const events::BatterySample& sample) {
    state_.sample_mv = sample.divider_mv;
    state_.external_power = sample.external_power;
    state_.charging = sample.external_power && sample.charger != events::ChargerLine::Released;
    state_.charged = sample.external_power && sample.charger == events::ChargerLine::Released;

    const bool plausible = plausible_mv(sample.divider_mv);
    if (!plausible) refused_++;
    if (!plausible || sample.external_power) {
        seen_ = 0;
        state_.cell_mv = sample.divider_mv;
        state_.percent = 0;
        state_.valid = false;
        return;
    }

    for (int i = kWindowSamples - 1; i > 0; i--) recent_[i] = recent_[i - 1];
    recent_[0] = sample.divider_mv;
    if (seen_ < kWindowSamples) seen_++;

    const uint16_t cell_mv =
        seen_ < kWindowSamples ? recent_[0] : median_of(recent_[0], recent_[1], recent_[2]);
    const uint8_t percent = percent_from_mv(curve_, cell_mv);
    state_.percent = state_.valid ? std::min(percent, state_.percent) : percent;
    state_.cell_mv = cell_mv;
    state_.valid = true;
}

}
