#include "core/power/charge_path.h"

namespace skyblip::power {

ChargeVerdict ChargePath::step(uint32_t now_ms, const ChargeLines& lines) {
    if (lines.button_down) {
        pressed_ = true;
        lit_ = false;
    }
    if (pressed_)
        return release_.settled(now_ms, lines.button_down) ? ChargeVerdict::Run
                                                           : ChargeVerdict::Stay;
    if (!lines.external_power) {
        lit_ = false;
        return ChargeVerdict::Off;
    }
    // INFO: fc 28nov26 the wait restarts on a charging line and on a cable back: test/tla/README.md
    if (lines.charging || lines.external_power_rose || !released_since_ms_)
        released_since_ms_ = now_ms;
    lit_ = lines.charging;
    if (lit_ || now_ms - *released_since_ms_ < kChargerSettleMs) return ChargeVerdict::Stay;
    return ChargeVerdict::Off;
}

}  // namespace skyblip::power
