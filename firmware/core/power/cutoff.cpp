#include "core/power/cutoff.h"

#include <iterator>

#include "core/events/sensor.h"

namespace skyblip::power {

namespace {

constexpr PowerLevel kDescending[] = {PowerLevel::Low, PowerLevel::Critical, PowerLevel::Flat};

int depth(PowerLevel level) {
    for (int i = 0; i < static_cast<int>(std::size(kDescending)); i++)
        if (kDescending[i] == level) return i + 1;
    return 0;
}

PowerLevel level_at(int step) { return kDescending[step]; }

uint8_t lengthened(uint8_t run) {
    return run < kLevelSamples ? static_cast<uint8_t>(run + 1) : run;
}

}

bool may_write(PowerLevel level, bool supply_warned, DurableWrite kind) {
    if (kind == DurableWrite::FlightRecord) return true;
    if (supply_warned) return false;
    return level != PowerLevel::Critical && level != PowerLevel::Flat;
}

bool may_refresh(PowerLevel level, bool supply_warned, PanelRefresh kind) {
    if (supply_warned) return false;
    if (kind == PanelRefresh::Park) return true;
    return level != PowerLevel::Flat;
}

void CutoffMonitor::on_supply_warning() {
    supply_warnings_++;
    supply_warned_ = true;
}

PowerLevel CutoffMonitor::apply(const events::BatterySample& sample) {
    if (level_ == PowerLevel::Flat) return level_;

    if (sample.divider_mv <= kImplausibleFloorMv) {
        implausible_++;
        forget_runs();
        return level_;
    }

    if (sample.external_power) {
        forget_runs();
        level_ = PowerLevel::Normal;
        return level_;
    }

    count(sample.divider_mv);
    level_ = settled(sample.divider_mv);
    return level_;
}

void CutoffMonitor::count(uint16_t divider_mv) {
    static_assert(std::size(kDescending) == kSteps,
                  "a step the monitor cannot count is a step nobody reaches");
    for (int i = 0; i < kSteps; i++) {
        const bool below = divider_mv < entered_below_mv(i);
        const bool cleared = divider_mv >= entered_below_mv(i) + kRecoveryMarginMv;
        below_[i] = below ? lengthened(below_[i]) : 0;
        cleared_[i] = cleared ? lengthened(cleared_[i]) : 0;
    }
}

void CutoffMonitor::forget_runs() {
    for (int i = 0; i < kSteps; i++) {
        below_[i] = 0;
        cleared_[i] = 0;
    }
}

PowerLevel CutoffMonitor::settled(uint16_t divider_mv) const {
    const int current = depth(level_);
    for (int i = kSteps - 1; i >= current; i--)
        if (below_[i] >= kLevelSamples) return level_at(i);

    if (level_ == PowerLevel::Unknown)
        return divider_mv >= ladder_.low_mv ? PowerLevel::Normal : PowerLevel::Unknown;

    int risen = current;
    while (risen > 0 && cleared_[risen - 1] >= kLevelSamples) risen--;
    return risen == 0 ? PowerLevel::Normal : level_at(risen - 1);
}

uint16_t CutoffMonitor::entered_below_mv(int step) const {
    switch (level_at(step)) {
        case PowerLevel::Low: return ladder_.low_mv;
        case PowerLevel::Critical: return ladder_.critical_mv;
        default: return kFlatMv;
    }
}

}
