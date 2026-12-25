#include "products/skypost/services/power.h"

#include "core/power/battery.h"
#include "core/power/wake.h"

namespace skyblip::skypost {

Status PowerService::begin(uint32_t now_ms) {
    const Status status = power_manager_.begin();
    begun_ = is_ok(status);
    read_ms_ = now_ms;
    if (!begun_ || !read()) return status;
    const bool too_low_to_start = !state_.external_power &&
                                  power::plausible_mv(state_.battery_mv) &&
                                  state_.battery_mv < power::kBootLockoutMv;
    locked_out_ = too_low_to_start;
    state_.battery_flat = too_low_to_start;
    command_charge(now_ms);
    return status;
}

void PowerService::apply(const events::BarometerSample& sample) {
    gate_.apply(sample);
    state_.box_temperature_dc.reset();
    if (!sample.temperature_valid) return;
    state_.box_temperature_dc = sample.temperature_dc;
    box_ms_ = sample.at_ms;
}

void PowerService::tick(uint32_t now_ms) {
    if (switched_off_ || now_ms - read_ms_ < kReadPeriodMs) return;
    if (!begun_) {
        (void)begin(now_ms);
        return;
    }
    read_ms_ = now_ms;
    if (read()) command_charge(now_ms);
}

bool PowerService::read() {
    ports::PowerReading reading{};
    if (!power_manager_.read(reading) || !reading.valid) {
        forget_reading();
        return false;
    }
    measure(reading);
    return true;
}

void PowerService::measure(const ports::PowerReading& reading) {
    if (reading.external_power) {
        cutoff_ = power::CutoffMonitor(power::kStationLadder);
        switched_off_ = false;
    }
    const bool plausible = power::plausible_mv(reading.battery_mv);
    if (reading.external_power || plausible)
        cutoff_.apply(events::BatterySample{reading.battery_mv, reading.external_power});

    state_.read = true;
    state_.external_power = reading.external_power;
    state_.charging = reading.charging;
    state_.battery_mv = reading.battery_mv;
    state_.level = cutoff_.level();
    locked_out_ = locked_out_ && !reading.external_power;
    state_.battery_flat = !reading.external_power && (locked_out_ || cutoff_.cutoff());
    state_.percent_valid = reading.soc_valid || (plausible && !reading.external_power);
    state_.percent = reading.soc_valid
                         ? reading.soc_percent
                         : power::percent_from_mv(figures_.pack.curve, reading.battery_mv);
    state_.hours_left.reset();
    if (state_.percent_valid)
        state_.hours_left = power::StationChargeGate::hours_left(state_.percent, figures_.pack_mah,
                                                                 figures_.draw_ma);
}

void PowerService::command_charge(uint32_t now_ms) {
    const power::StationChargeDecision decision = gate_.decide(state_.external_power, now_ms);
    state_.charge = decision.condition;
    state_.charger_obeys = power_manager_.set_charge_enabled(decision.allow_charge);
    if (!decision.allow_charge && state_.charger_obeys) state_.charging = false;
    if (now_ms - box_ms_ > power::kStationTempStaleCeilingMs) state_.box_temperature_dc.reset();
}

void PowerService::forget_reading() {
    const bool flat = state_.battery_flat;
    const std::optional<int16_t> box_temperature_dc = state_.box_temperature_dc;
    state_ = PowerState{};
    state_.battery_flat = flat;
    state_.box_temperature_dc = box_temperature_dc;
}

bool PowerService::switch_off() {
    if (!switched_off_) switched_off_ = power_manager_.power_off();
    return switched_off_;
}

}
