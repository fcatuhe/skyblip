#ifndef SKYBLIP_CORE_INDICATION_SIGN_H
#define SKYBLIP_CORE_INDICATION_SIGN_H

#include <algorithm>
#include <cstdint>

#include "core/indication/lamp.h"
#include "core/power/shutdown.h"

namespace skyblip::indication {

struct Sign {
    Colour lamp;
    uint8_t pulses;
    uint16_t pulse_ms;
    uint16_t gap_ms;
    uint16_t lead_ms;
    Tier tier;
};

// TODO: fc 13nov26 no hand has felt these through a motor that spins up, until #169 benches one
constexpr uint16_t kSignOnPulseMs = 400;
constexpr uint16_t kSignOffPulseMs = 150;
constexpr uint16_t kSignOffGapMs = 150;

inline constexpr Sign kSignOn{Colour::Green, 1, kSignOnPulseMs, 0, 0, Tier::Status};
inline constexpr Sign kSignOff{Colour::Red,  3, kSignOffPulseMs, kSignOffGapMs, kSignOffGapMs,
                               Tier::Caution};
inline constexpr Sign kSignNoTx{Colour::None, 1, kSignOnPulseMs, 0, 0, Tier::Status};

constexpr uint32_t length_ms(const Sign& sign) {
    return sign.lead_ms + static_cast<uint32_t>(sign.pulses) * sign.pulse_ms +
           static_cast<uint32_t>(sign.pulses - 1) * sign.gap_ms;
}

constexpr uint16_t shortest_phase_ms(const Sign& sign) {
    return sign.pulses > 1 ? std::min(sign.pulse_ms, sign.gap_ms) : sign.pulse_ms;
}

constexpr uint16_t kSignShortestPhaseMs =
    std::min(shortest_phase_ms(kSignOn), shortest_phase_ms(kSignOff));

static_assert(kSignShortestPhaseMs >= kShortestFlashEyeCanCatchMs, "a pulse a glance would miss");
static_assert(kSignOn.pulses != kSignOff.pulses, "on and off have to be told apart by the hand");
static_assert(length_ms(kSignOff) < power::kParkSettleMs,
              "the off sign ends inside the wait every shutdown already spends parking");

constexpr bool off_soon_winks_the_off_sign() {
    for (const Row& row : kTable) {
        if (row.condition != Condition::OffSoon) continue;
        const Indication& winks = row.indication;
        return winks.lamp == kSignOff.lamp && winks.flashes == kSignOff.pulses &&
               winks.between_ms == kSignOff.gap_ms;
    }
    return false;
}

static_assert(off_soon_winks_the_off_sign(),
              "the countdown to a switch-off winks the off sign it ends on, in small");

struct Signal {
    Colour lamp{Colour::None};
    Tier tier{Tier::Status};
    bool vibrating{false};
};

class SignPlayer {
   public:
    void begin(const Sign& sign, uint32_t now_ms);
    void cancel() { sign_ = nullptr; }
    Signal update(uint32_t now_ms);

    bool playing() const { return sign_ != nullptr; }

   private:
    const Sign* sign_{nullptr};
    uint32_t started_ms_{0};
};

}

#endif
