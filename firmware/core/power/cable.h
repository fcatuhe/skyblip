#ifndef SKYBLIP_CORE_POWER_CABLE_H
#define SKYBLIP_CORE_POWER_CABLE_H

#include <cstdint>
#include <optional>

namespace skyblip::power {

enum class Switch : uint8_t { Button = 0, Cable = 1 };

constexpr uint32_t kCableGoneHoldMs = 300000;

constexpr uint8_t off_in_min(uint32_t off_in_ms) {
    const uint32_t minutes = (off_in_ms + 59999) / 60000;
    return static_cast<uint8_t>(minutes < 1 ? 1 : minutes);
}

class CableWatch {
   public:
    bool gone(uint32_t now_ms, bool external_power, bool kept_on);
    std::optional<uint32_t> off_in_ms(uint32_t now_ms) const;
    void arm() { seen_ = true; }
    void drop_hold() { gone_since_ms_.reset(); }

   private:
    std::optional<uint32_t> gone_since_ms_{};
    bool seen_{false};
};

}

#endif
