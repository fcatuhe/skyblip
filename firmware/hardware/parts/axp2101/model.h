#ifndef SKYBLIP_HARDWARE_MODEL_AXP2101_H
#define SKYBLIP_HARDWARE_MODEL_AXP2101_H

#include <cstdint>

#include "hardware/io/io.h"

namespace skyblip::models {

class Axp2101 : public io::I2c {
   public:
    static constexpr uint8_t kAddress = 0x34;
    static constexpr uint8_t kChipId = 0x4A;
    static constexpr uint8_t kRegisterStatus1 = 0x00;
    static constexpr uint8_t kRegisterStatus2 = 0x01;
    static constexpr uint8_t kRegisterChipId = 0x03;
    static constexpr uint8_t kRegisterCommonConfig = 0x10;
    static constexpr uint8_t kRegisterModuleEnable = 0x18;
    static constexpr uint8_t kRegisterPowerOffVoltage = 0x24;
    static constexpr uint8_t kRegisterAdcEnable = 0x30;
    static constexpr uint8_t kRegisterBatteryVoltageHigh = 0x34;
    static constexpr uint8_t kRegisterBatteryVoltageLow = 0x35;
    static constexpr uint8_t kRegisterTsPinControl = 0x50;
    static constexpr uint8_t kRegisterChargeCurrent = 0x62;
    static constexpr uint8_t kRegisterChargeTarget = 0x64;
    static constexpr uint8_t kRegisterLdoEnable = 0x90;
    static constexpr uint8_t kRegisterAldo1Voltage = 0x92;
    static constexpr uint8_t kRegisterAldo4Voltage = 0x95;
    static constexpr uint8_t kRegisterBatteryPercent = 0xA4;
    static constexpr int kNoRegister = -1;
    static constexpr int kAldos = 4;

    Axp2101() { power_on_reset(); }

    bool write(uint8_t address, const uint8_t* data, size_t bytes) override {
        if (!acknowledges(address) || bytes == 0) return false;
        if (bytes > 1 && data[0] == refused_write) return false;
        pointer = data[0];
        for (size_t i = 0; i + 1 < bytes; i += 2) write_register(data[i], data[i + 1]);
        return true;
    }

    bool read(uint8_t address, uint8_t* out, size_t bytes) override {
        if (!acknowledges(address) || pointer == refused_read) return false;
        latch_measurements();
        for (size_t i = 0; i < bytes; i++) out[i] = registers[static_cast<uint8_t>(pointer + i)];
        return true;
    }

    void power_on_reset() {
        for (uint8_t& byte : registers) byte = 0;
        registers[kRegisterChipId] = kChipId;
        registers[kRegisterCommonConfig] = 0x30;
        registers[kRegisterModuleEnable] = kModuleGauge | kModuleCellCharge;
        registers[kRegisterAdcEnable] = kAdcTsPin | kAdcBattery;
        registers[kRegisterTsPinControl] = 0x02;
        registers[kRegisterChargeCurrent] = 0x09;
        registers[kRegisterChargeTarget] = 0x03;
        for (uint16_t& mv : switched_on_at_mv_) mv = 0;
        powered_off_ = false;
    }

    bool aldo_on(int number) const {
        return !powered_off_ && (registers[kRegisterLdoEnable] & aldo_bit(number)) != 0;
    }
    uint16_t aldo_mv(int number) const {
        return static_cast<uint16_t>(500 + 100 * registers[kRegisterAldo1Voltage + number - 1]);
    }
    uint16_t aldo_switched_on_at_mv(int number) const { return switched_on_at_mv_[number - 1]; }

    bool charge_enabled() const {
        return (registers[kRegisterModuleEnable] & kModuleCellCharge) != 0;
    }
    bool gauge_enabled() const { return (registers[kRegisterModuleEnable] & kModuleGauge) != 0; }
    uint16_t charge_target_mv() const {
        static constexpr uint16_t kTargetsMv[8] = {0, 4000, 4100, 4200, 4350, 4400, 0, 0};
        return kTargetsMv[registers[kRegisterChargeTarget] & 0x07];
    }
    uint16_t charge_current_ma() const {
        const int code = registers[kRegisterChargeCurrent] & 0x1F;
        return static_cast<uint16_t>(code <= 8 ? 25 * code : 200 + 100 * (code - 8));
    }
    uint16_t power_off_mv() const {
        return static_cast<uint16_t>(2600 + 100 * (registers[kRegisterPowerOffVoltage] & 0x07));
    }
    bool ts_pin_gates_charger() const {
        return (registers[kRegisterTsPinControl] & kTsPinIgnoredByCharger) == 0;
    }
    bool ts_pin_driven() const { return (registers[kRegisterTsPinControl] & 0x0C) != 0; }
    bool ts_pin_measured() const { return (registers[kRegisterAdcEnable] & kAdcTsPin) != 0; }
    bool charging() const {
        return vbus_present && battery_present && charge_enabled() && !ts_pin_gates_charger() &&
               !powered_off_ && battery_mv < charge_target_mv();
    }
    bool powered_off() const { return powered_off_; }

    uint8_t registers[256]{};
    uint8_t pointer{0};
    bool answers{true};
    int refused_write{kNoRegister};
    int refused_read{kNoRegister};
    bool vbus_present{false};
    bool battery_present{true};
    uint16_t battery_mv{3800};
    uint8_t battery_percent{60};
    int writes{0};

   private:
    static constexpr uint8_t kModuleGauge = 1 << 3;
    static constexpr uint8_t kModuleCellCharge = 1 << 1;
    static constexpr uint8_t kAdcTsPin = 1 << 1;
    static constexpr uint8_t kAdcBattery = 1 << 0;
    static constexpr uint8_t kTsPinIgnoredByCharger = 1 << 4;
    static constexpr uint8_t kSoftPowerOff = 1 << 0;

    static constexpr uint8_t aldo_bit(int number) {
        return static_cast<uint8_t>(1 << (number - 1));
    }

    bool acknowledges(uint8_t address) const {
        return address == kAddress && answers && !powered_off_;
    }

    static uint8_t writable_bits(uint8_t register_address) {
        if (register_address >= kRegisterAldo1Voltage && register_address <= kRegisterAldo4Voltage)
            return 0x1F;
        switch (register_address) {
            case kRegisterCommonConfig: return 0x3F;
            case kRegisterModuleEnable: return 0x0F;
            case kRegisterPowerOffVoltage: return 0x07;
            case kRegisterAdcEnable: return 0x3F;
            case kRegisterTsPinControl: return 0x1F;
            case kRegisterChargeCurrent: return 0x1F;
            case kRegisterChargeTarget: return 0x07;
            case kRegisterLdoEnable: return 0xFF;
            default: return 0;
        }
    }

    void write_register(uint8_t register_address, uint8_t value) {
        writes++;
        const uint8_t writable = writable_bits(register_address);
        const uint8_t before = registers[register_address];
        registers[register_address] =
            static_cast<uint8_t>((before & ~writable) | (value & writable));
        if (register_address == kRegisterLdoEnable) note_switched_on(before);
        if (register_address == kRegisterCommonConfig && (value & kSoftPowerOff) != 0)
            powered_off_ = true;
    }

    void note_switched_on(uint8_t before) {
        const int risen = registers[kRegisterLdoEnable] & ~before;
        for (int number = 1; number <= kAldos; number++)
            if ((risen & aldo_bit(number)) != 0) switched_on_at_mv_[number - 1] = aldo_mv(number);
    }

    void latch_measurements() {
        registers[kRegisterStatus1] =
            static_cast<uint8_t>((vbus_present ? 1 << 5 : 0) | (battery_present ? 1 << 3 : 0));
        const int direction = charging() ? 0b01 : (vbus_present ? 0b00 : 0b10);
        registers[kRegisterStatus2] = static_cast<uint8_t>(direction << 5 | 1 << 4);
        const bool measured = battery_present && (registers[kRegisterAdcEnable] & kAdcBattery) != 0;
        const uint16_t mv = measured ? battery_mv : uint16_t{0};
        registers[kRegisterBatteryVoltageHigh] = static_cast<uint8_t>((mv >> 8) & 0x3F);
        registers[kRegisterBatteryVoltageLow] = static_cast<uint8_t>(mv);
        registers[kRegisterBatteryPercent] = gauge_enabled() ? battery_percent : uint8_t{0};
    }

    uint16_t switched_on_at_mv_[kAldos]{};
    bool powered_off_{false};
};

}

#endif
