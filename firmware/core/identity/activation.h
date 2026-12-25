#ifndef SKYBLIP_CORE_IDENTITY_ACTIVATION_H
#define SKYBLIP_CORE_IDENTITY_ACTIVATION_H

#include <cstdint>
#include <optional>

#include "core/settings/address.h"

namespace skyblip::identity {

struct Activation {
    std::optional<uint16_t> serial{};
    uint16_t bluetooth_tag{0};

    bool activated() const { return serial.has_value(); }
    settings::AirAddress address() const {
        if (!serial) return std::nullopt;
        return settings::address_of(*serial);
    }
};

inline bool operator==(const Activation& a, const Activation& b) {
    return a.serial == b.serial && a.bluetooth_tag == b.bluetooth_tag;
}
inline bool operator!=(const Activation& a, const Activation& b) { return !(a == b); }

constexpr int kBluetoothNameBytes = 24;
constexpr int kProductWordBytes = kBluetoothNameBytes - 7;
static_assert(sizeof("activate 3F2A skyBlip") - 1 <= kBluetoothNameBytes,
              "the unactivated name fits");

int bluetooth_name(char* out, int capacity, const char* product, const Activation& activation,
                   const char* brand);
int bluetooth_name(char* out, int capacity, const char* product, const Activation& activation);

using NameRule = int (*)(char* out, int capacity, const char* product,
                         const Activation& activation);

}

#endif
