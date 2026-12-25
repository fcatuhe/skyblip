#include "hardware/parts/axp2101/axp2101.h"

namespace skyblip::parts {

namespace {

constexpr uint16_t kFineCurrentStepMa = 25;
constexpr uint16_t kFineCurrentCeilingMa = 200;
constexpr uint16_t kCoarseCurrentStepMa = 100;
constexpr uint8_t kCoarseCurrentFirstCode = kFineCurrentCeilingMa / kFineCurrentStepMa;

constexpr uint16_t kPowerOffFloorMv = 2600;
constexpr uint16_t kPowerOffCeilingMv = 3300;
constexpr uint16_t kPowerOffStepMv = 100;

Result<uint8_t> charge_target_code(uint16_t target_mv) {
    switch (target_mv) {
        case 4000: return uint8_t{0b001};
        case 4100: return uint8_t{0b010};
        case 4200: return uint8_t{0b011};
        default: return Status::OutOfRange;
    }
}

Result<uint8_t> charge_current_code(uint16_t current_ma) {
    if (current_ma == 0 || current_ma > Axp2101::kChargeCurrentCeilingMa) return Status::OutOfRange;
    if (current_ma <= kFineCurrentCeilingMa) {
        if (current_ma % kFineCurrentStepMa != 0) return Status::OutOfRange;
        return static_cast<uint8_t>(current_ma / kFineCurrentStepMa);
    }
    if (current_ma % kCoarseCurrentStepMa != 0) return Status::OutOfRange;
    return static_cast<uint8_t>(kCoarseCurrentFirstCode +
                                (current_ma - kFineCurrentCeilingMa) / kCoarseCurrentStepMa);
}

Result<uint8_t> power_off_code(uint16_t power_off_mv) {
    if (power_off_mv < kPowerOffFloorMv || power_off_mv > kPowerOffCeilingMv ||
        power_off_mv % kPowerOffStepMv != 0)
        return Status::OutOfRange;
    return static_cast<uint8_t>((power_off_mv - kPowerOffFloorMv) / kPowerOffStepMv);
}

}

Status Axp2101::begin() {
    ready_ = false;
    uint8_t chip_id = 0;
    if (!read_registers(kRegisterChipId, &chip_id, 1)) return Status::Down;
    if ((chip_id & kChipIdMask) != kChipId) return Status::Mismatch;

    if (!update_register(kRegisterModuleEnable, kModuleCellCharge, 0)) return Status::Down;
    charge_enabled_ = false;

    const Result<Codes> codes = encode(config_);
    if (!codes.ok()) return codes.status();
    if (!configure(codes.value())) return Status::Down;
    ready_ = true;
    return Status::Ok;
}

Result<Axp2101::Codes> Axp2101::encode(const Config& config) {
    const Result<uint8_t> charge_target = charge_target_code(config.charge_target_mv);
    const Result<uint8_t> charge_current = charge_current_code(config.charge_current_ma);
    const Result<uint8_t> power_off = power_off_code(config.power_off_mv);
    if (!charge_target.ok() || !charge_current.ok() || !power_off.ok()) return Status::OutOfRange;
    return Codes{charge_target.value(), charge_current.value(), power_off.value()};
}

bool Axp2101::configure(const Codes& codes) {
    return update_register(kRegisterTsPinControl, kTsPinFunctionMask, kTsPinIgnoredByCharger) &&
           update_register(kRegisterAdcEnable, kAdcTsPin | kAdcBattery, kAdcBattery) &&
           update_register(kRegisterModuleEnable, kModuleGauge, kModuleGauge) &&
           update_register(kRegisterChargeTarget, kChargeTargetMask, codes.charge_target) &&
           update_register(kRegisterChargeCurrent, kChargeCurrentMask, codes.charge_current) &&
           update_register(kRegisterPowerOffVoltage, kPowerOffVoltageMask, codes.power_off) &&
           enable(kSensorBus) && enable(ldo_of(Rail::Sensors)) && enable(ldo_of(Rail::Radio)) &&
           enable(ldo_of(Rail::Gnss));
}

bool Axp2101::enable_rail(Rail rail) { return ready_ && enable(ldo_of(rail)); }

bool Axp2101::disable_rail(Rail rail) {
    return ready_ && update_register(kRegisterLdoEnable, ldo_of(rail).enable_bit, 0);
}

bool Axp2101::enable(Ldo ldo) {
    return write_register(ldo.voltage_register, kRailCode) &&
           update_register(kRegisterLdoEnable, ldo.enable_bit, ldo.enable_bit);
}

bool Axp2101::set_charge_enabled(bool enabled) {
    if (!ready_ || !update_register(kRegisterModuleEnable, kModuleCellCharge,
                                    enabled ? kModuleCellCharge : uint8_t{0}))
        return false;
    charge_enabled_ = enabled;
    return true;
}

bool Axp2101::read(ports::PowerReading& out) {
    out = {};
    uint8_t status[2] = {};
    uint8_t modules = 0;
    uint8_t voltage[2] = {};
    uint8_t percent = 0;
    if (!ready_ || !read_registers(kRegisterStatus, status, sizeof(status)) ||
        !read_registers(kRegisterModuleEnable, &modules, 1) ||
        !read_registers(kRegisterBatteryVoltage, voltage, sizeof(voltage)) ||
        !read_registers(kRegisterBatteryPercent, &percent, 1))
        return false;

    charge_enabled_ = (modules & kModuleCellCharge) != 0;
    out.valid = true;
    out.external_power = (status[0] & kStatusVbusGood) != 0;
    out.charging = (status[1] & kCurrentDirectionMask) == kCurrentDirectionCharging;
    if ((status[0] & kStatusBatteryPresent) == 0) return true;

    out.battery_mv =
        static_cast<uint16_t>((voltage[0] & kBatteryVoltageHighMask) << 8 | voltage[1]);
    out.soc_valid = (modules & kModuleGauge) != 0 && percent <= kFullPercent;
    out.soc_percent = out.soc_valid ? percent : uint8_t{0};
    return true;
}

bool Axp2101::power_off() {
    return ready_ &&
           update_register(kRegisterCommonConfig, kCommonConfigPowerOff, kCommonConfigPowerOff);
}

bool Axp2101::read_registers(uint8_t register_address, uint8_t* out, size_t bytes) const {
    return bus_.write(kAddress, &register_address, 1) && bus_.read(kAddress, out, bytes);
}

bool Axp2101::write_register(uint8_t register_address, uint8_t value) {
    const uint8_t pair[2] = {register_address, value};
    return bus_.write(kAddress, pair, sizeof(pair));
}

bool Axp2101::update_register(uint8_t register_address, uint8_t mask, uint8_t value) {
    uint8_t current = 0;
    if (!read_registers(register_address, &current, 1)) return false;
    return write_register(register_address,
                          static_cast<uint8_t>((current & ~mask) | (value & mask)));
}

}
