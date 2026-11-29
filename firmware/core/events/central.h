#ifndef SKYBLIP_CORE_EVENTS_CENTRAL_H
#define SKYBLIP_CORE_EVENTS_CENTRAL_H

#include <array>
#include <cstdint>

namespace skyblip::events {

struct BluetoothAddress {
    uint8_t type{0};
    std::array<uint8_t, 6> bytes{};
};

inline bool operator==(const BluetoothAddress& a, const BluetoothAddress& b) {
    return a.type == b.type && a.bytes == b.bytes;
}
inline bool operator!=(const BluetoothAddress& a, const BluetoothAddress& b) { return !(a == b); }

constexpr uint16_t bluetooth_tag(const BluetoothAddress& address) {
    return static_cast<uint16_t>(address.bytes[0] | (address.bytes[1] << 8));
}

constexpr int kAdvertisedNameBytes = 29;

enum class CentralEventType : uint8_t { Found, Up, Down };

struct CentralEvent {
    CentralEventType type{CentralEventType::Down};
    BluetoothAddress address{};
    uint16_t payload_bytes{0};
    char name[kAdvertisedNameBytes + 1]{};
};

}

#endif
