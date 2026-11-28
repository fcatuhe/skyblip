#ifndef SKYBLIP_CORE_POWER_RESET_REASON_H
#define SKYBLIP_CORE_POWER_RESET_REASON_H

#include <cstdint>

namespace skyblip::power {

enum class ResetCause : uint32_t {
    None = 0,
    PowerOn = 1u << 0,
    Pin = 1u << 1,
    Brownout = 1u << 2,
    Software = 1u << 3,
    Watchdog = 1u << 4,
    Lockup = 1u << 5,
    LowPowerWake = 1u << 6,
    Debug = 1u << 7,
    UsbVbus = 1u << 8,
};

constexpr ResetCause operator|(ResetCause left, ResetCause right) {
    return static_cast<ResetCause>(static_cast<uint32_t>(left) | static_cast<uint32_t>(right));
}

constexpr ResetCause& operator|=(ResetCause& left, ResetCause right) {
    left = left | right;
    return left;
}

constexpr bool has_cause(ResetCause set, ResetCause wanted) {
    return (static_cast<uint32_t>(set) & static_cast<uint32_t>(wanted)) != 0;
}

enum class ResetReason : uint8_t {
    Unknown = 0,
    PowerOn = 1,
    Pin = 2,
    Brownout = 3,
    Software = 4,
    Watchdog = 5,
    Lockup = 6,
    ChargerWake = 7,
    LowPowerWake = 8,
    Debug = 9,
};

ResetReason classify(ResetCause causes);

const char* to_string(ResetReason reason);

}

#endif
