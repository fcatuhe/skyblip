#ifndef SKYBLIP_HARDWARE_PARTS_AXP2101_AXP2101_H
#define SKYBLIP_HARDWARE_PARTS_AXP2101_AXP2101_H

#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "hardware/io/io.h"
#include "ports/power_manager.h"

namespace skyblip::parts {

class Axp2101 : public ports::PowerManager {
   public:
    static constexpr uint8_t kAddress = 0x34;
    static constexpr uint8_t kChipId = 0x4A;
    static constexpr uint8_t kChipIdMask = 0xCF;

    static constexpr uint16_t kChargeTargetMv = 4000;
    static constexpr uint16_t kChargeCurrentMa = 500;
    static constexpr uint16_t kChargeCurrentCeilingMa = 1000;
    static constexpr uint16_t kPowerOffMv = 3000;
    static constexpr uint16_t kRailMv = 3300;

    enum class Rail : uint8_t { Sensors, Radio, Gnss };

    struct Config {
        uint16_t charge_target_mv{kChargeTargetMv};
        uint16_t charge_current_ma{kChargeCurrentMa};
        uint16_t power_off_mv{kPowerOffMv};
    };

    explicit Axp2101(io::I2c& bus) : Axp2101(bus, Config{}) {}
    Axp2101(io::I2c& bus, const Config& config) : bus_(bus), config_(config) {}

    Status begin() override;
    [[nodiscard]] bool enable_rail(Rail rail);
    [[nodiscard]] bool disable_rail(Rail rail);
    [[nodiscard]] bool set_charge_enabled(bool enabled) override;
    bool read(ports::PowerReading& out) override;
    [[nodiscard]] bool power_off() override;
    bool charging_enabled() const override { return charge_enabled_; }

   private:
    static constexpr uint8_t kRegisterStatus = 0x00;
    static constexpr uint8_t kRegisterChipId = 0x03;
    static constexpr uint8_t kRegisterCommonConfig = 0x10;
    static constexpr uint8_t kRegisterModuleEnable = 0x18;
    static constexpr uint8_t kRegisterPowerOffVoltage = 0x24;
    static constexpr uint8_t kRegisterAdcEnable = 0x30;
    static constexpr uint8_t kRegisterBatteryVoltage = 0x34;
    static constexpr uint8_t kRegisterTsPinControl = 0x50;
    static constexpr uint8_t kRegisterChargeCurrent = 0x62;
    static constexpr uint8_t kRegisterChargeTarget = 0x64;
    static constexpr uint8_t kRegisterLdoEnable = 0x90;
    static constexpr uint8_t kRegisterAldo1Voltage = 0x92;
    static constexpr uint8_t kRegisterAldo2Voltage = 0x93;
    static constexpr uint8_t kRegisterAldo3Voltage = 0x94;
    static constexpr uint8_t kRegisterAldo4Voltage = 0x95;
    static constexpr uint8_t kRegisterBatteryPercent = 0xA4;

    static constexpr uint8_t kStatusVbusGood = 1 << 5;
    static constexpr uint8_t kStatusBatteryPresent = 1 << 3;
    static constexpr uint8_t kCurrentDirectionMask = 0b11 << 5;
    static constexpr uint8_t kCurrentDirectionCharging = 0b01 << 5;
    static constexpr uint8_t kCommonConfigPowerOff = 1 << 0;
    static constexpr uint8_t kModuleGauge = 1 << 3;
    static constexpr uint8_t kModuleCellCharge = 1 << 1;
    static constexpr uint8_t kPowerOffVoltageMask = 0x07;
    static constexpr uint8_t kAdcTsPin = 1 << 1;
    static constexpr uint8_t kAdcBattery = 1 << 0;
    static constexpr uint8_t kBatteryVoltageHighMask = 0x3F;
    static constexpr uint8_t kTsPinFunctionMask = 0x1F;
    static constexpr uint8_t kTsPinIgnoredByCharger = 1 << 4;
    static constexpr uint8_t kChargeCurrentMask = 0x1F;
    static constexpr uint8_t kChargeTargetMask = 0x07;

    static constexpr uint16_t kRailFloorMv = 500;
    static constexpr uint16_t kRailStepMv = 100;
    static constexpr uint8_t kRailCode = (kRailMv - kRailFloorMv) / kRailStepMv;
    static constexpr uint8_t kFullPercent = 100;

    struct Ldo {
        uint8_t enable_bit;
        uint8_t voltage_register;
    };
    static constexpr Ldo kAldo1{1 << 0, kRegisterAldo1Voltage};
    static constexpr Ldo kAldo2{1 << 1, kRegisterAldo2Voltage};
    static constexpr Ldo kAldo3{1 << 2, kRegisterAldo3Voltage};
    static constexpr Ldo kAldo4{1 << 3, kRegisterAldo4Voltage};
    static constexpr Ldo kSensorBus = kAldo2;

    static constexpr Ldo ldo_of(Rail rail) {
        switch (rail) {
            case Rail::Sensors: return kAldo1;
            case Rail::Radio: return kAldo3;
            case Rail::Gnss: return kAldo4;
        }
        return kAldo1;
    }

    struct Codes {
        uint8_t charge_target;
        uint8_t charge_current;
        uint8_t power_off;
    };

    static Result<Codes> encode(const Config& config);

    bool configure(const Codes& codes);
    bool enable(Ldo ldo);
    bool read_registers(uint8_t register_address, uint8_t* out, size_t bytes) const;
    bool write_register(uint8_t register_address, uint8_t value);
    bool update_register(uint8_t register_address, uint8_t mask, uint8_t value);

    io::I2c& bus_;
    Config config_;
    bool ready_{false};
    bool charge_enabled_{false};
};

}

#endif
