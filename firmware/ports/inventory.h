#ifndef SKYBLIP_PORTS_INVENTORY_H
#define SKYBLIP_PORTS_INVENTORY_H

#include <cstdint>

namespace skyblip::ports {

enum class HapticKind : uint8_t { None, PinMotor, WaveformDriver };

struct Inventory {
    static constexpr int kMaxI2cAddresses = 8;
    uint8_t i2c_addresses[kMaxI2cAddresses]{};
    uint8_t i2c_count{0};

    uint8_t barometer_address{0};
    const char* panel_name{"?"};
    HapticKind haptic{HapticKind::None};
    bool rtc_fitted{false};

    bool has_i2c_address(uint8_t address) const {
        for (uint8_t i = 0; i < i2c_count; i++)
            if (i2c_addresses[i] == address) return true;
        return false;
    }

    bool add_i2c_address(uint8_t address) {
        if (i2c_count >= kMaxI2cAddresses || has_i2c_address(address)) return false;
        uint8_t at = i2c_count;
        while (at > 0 && i2c_addresses[at - 1] > address) {
            i2c_addresses[at] = i2c_addresses[at - 1];
            at--;
        }
        i2c_addresses[at] = address;
        i2c_count++;
        return true;
    }
};

}

#endif
