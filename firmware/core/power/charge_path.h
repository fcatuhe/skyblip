#ifndef SKYBLIP_CORE_POWER_CHARGE_PATH_H
#define SKYBLIP_CORE_POWER_CHARGE_PATH_H

#include <cstdint>
#include <optional>

#include "core/power/shutdown.h"
#include "core/power/wake.h"

namespace skyblip::power {

constexpr uint32_t kChargePassMs = 50;

// TODO: fc 28nov26 a guess over a charger's start, until #169 times P1.03 after the cable goes in
constexpr uint32_t kChargerSettleMs = 2000;

enum class ChargeVerdict : uint8_t { Stay, Run, Off };

constexpr std::optional<Underway> restart_on_system_off(bool charges_while_off, bool recovery_armed,
                                                        Switch power_switch, bool external_power,
                                                        bool external_power_rose) {
    if (recovery_armed || !external_power || !external_power_rose) return std::nullopt;
    if (power_switch == Switch::Cable) return Underway::Running;
    if (charges_while_off) return Underway::Charging;
    return std::nullopt;
}

struct ChargeLines {
    bool external_power{false};
    bool external_power_rose{false};
    bool charging{false};
    bool button_down{false};
};

class ChargePath {
   public:
    ChargeVerdict step(uint32_t now_ms, const ChargeLines& lines);

    bool lit() const { return lit_; }

   private:
    std::optional<uint32_t> released_since_ms_{};
    ButtonRelease release_{};
    bool pressed_{false};
    bool lit_{false};
};

}

#endif
