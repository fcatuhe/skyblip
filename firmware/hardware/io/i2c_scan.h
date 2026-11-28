#ifndef SKYBLIP_HARDWARE_IO_I2C_SCAN_H
#define SKYBLIP_HARDWARE_IO_I2C_SCAN_H

#include <cstdint>

#include "hardware/io/io.h"
#include "ports/inventory.h"

namespace skyblip::io {

constexpr uint8_t kI2cFirstAddress = 0x08;
constexpr uint8_t kI2cLastAddress = 0x77;

inline void scan_i2c(I2c& bus, ports::Inventory& inventory) {
    for (uint8_t address = kI2cFirstAddress; address <= kI2cLastAddress; address++)
        if (bus.write(address, nullptr, 0)) inventory.add_i2c_address(address);
}

}

#endif
