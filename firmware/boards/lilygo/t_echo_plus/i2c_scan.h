#ifndef SKYBLIP_BOARDS_T_ECHO_PLUS_I2C_SCAN_H
#define SKYBLIP_BOARDS_T_ECHO_PLUS_I2C_SCAN_H

#include <cstdint>

#include "hardware/io/io.h"
#include "hardware/parts/bhi260/bhi260.h"
#include "hardware/parts/bme280/bme280.h"
#include "hardware/parts/drv2605/drv2605.h"
#include "ports/inventory.h"

namespace skyblip::boards::t_echo_plus {

constexpr uint8_t kRtcAddress = 0x51;
constexpr uint8_t kI2cFirstAddress = 0x08;
constexpr uint8_t kI2cLastAddress = 0x77;

constexpr const char* i2c_role(uint8_t address) {
    switch (address) {
        case parts::Bhi260::kAddress:
        case parts::Bhi260::kAddressAlternate: return "IMU";
        case kRtcAddress: return "RTC";
        case parts::Drv2605::kAddress: return "HAPTIC";
        case parts::Bme280::kAddressPrimary:
        case parts::Bme280::kAddressAlternate: return "BARO";
    }
    return nullptr;
}

inline void scan_i2c(io::I2c& bus, ports::Inventory& inventory) {
    for (uint8_t address = kI2cFirstAddress; address <= kI2cLastAddress; address++)
        if (bus.write(address, nullptr, 0)) inventory.add_i2c_address(address);
    inventory.rtc_fitted = inventory.has_i2c_address(kRtcAddress);
}

}

#endif
