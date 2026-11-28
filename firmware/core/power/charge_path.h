#ifndef SKYBLIP_CORE_POWER_CHARGE_PATH_H
#define SKYBLIP_CORE_POWER_CHARGE_PATH_H

#include <cstdint>
#include <optional>

#include "core/power/shutdown.h"

namespace skyblip::power {

// INFO: fc 28nov26 the lines are polled, and a press shorter than a pass is not a press
constexpr uint32_t kChargePassMs = 50;

// TODO: fc 28nov26 a guess over a charger's start, until #169 times P1.03 after the cable goes in
constexpr uint32_t kChargerSettleMs = 2000;

enum class ChargeVerdict : uint8_t { Stay, Run, Off };

// INFO: fc 28nov26 a restart writes no UF2 magic, so a cable in never cancels an armed recovery
constexpr bool restarts_into_charge(bool charges_while_off, bool recovery_armed,
                                    bool external_power_rose) {
    return charges_while_off && !recovery_armed && external_power_rose;
}

struct ChargeLines {
    bool external_power{false};
    bool external_power_rose{false};
    bool charging{false};
    bool button_down{false};
};

// INFO: fc 28nov26 a switched-off unit on the cable, red while it charges: README.md, Charge path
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

}  // namespace skyblip::power

#endif
