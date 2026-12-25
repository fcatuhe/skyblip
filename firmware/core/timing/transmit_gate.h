#ifndef SKYBLIP_CORE_TIMING_TRANSMIT_GATE_H
#define SKYBLIP_CORE_TIMING_TRANSMIT_GATE_H

#include <cstdint>
#include <optional>

namespace skyblip::timing {

enum class NoTx : uint8_t {
    None = 0,
    Address = 1,
    Radio = 2,
    Gnss = 3,
    Fix = 4,
    Utc = 5,
    Pps = 6,
    Held = 7,
};

constexpr const char* to_string(NoTx reason) {
    switch (reason) {
        case NoTx::None: return "";
        case NoTx::Address: return "ADDRESS";
        case NoTx::Radio: return "RADIO";
        case NoTx::Gnss: return "GNSS";
        case NoTx::Fix: return "FIX";
        case NoTx::Utc: return "UTC";
        case NoTx::Pps: return "PPS";
        case NoTx::Held: return "HELD";
    }
    return "";
}

struct Requirements {
    bool address{false};
    bool radio{false};
    bool receiver{false};
    bool fix{false};
    bool settled{false};
    bool utc{false};
    bool pps{false};
    bool positions{false};
};

NoTx first_unmet(const Requirements& met);

class TransmitGate {
   public:
    static constexpr uint32_t kNoTxHoldMs = 10000;
    static constexpr uint32_t kVerdictSettleMs = 10000;
    static constexpr uint32_t kPositionsHeldCeilingMs = 5000;

    void judge(const Requirements& met, uint32_t now_ms);

    bool transmits() const { return transmits_; }
    bool on_air() const { return transmits_ && unmet_ == NoTx::None; }
    NoTx unmet() const { return unmet_; }
    NoTx shown() const { return shown_; }
    NoTx held() const { return held_; }
    const Requirements& met() const { return met_; }

   private:
    NoTx shown_now(uint32_t now_ms) const;
    NoTx held_now(uint32_t now_ms) const;
    bool judged(uint32_t now_ms) const;

    Requirements met_{};
    std::optional<uint32_t> first_fix_ms_{};
    std::optional<uint32_t> unmet_since_ms_{};
    std::optional<uint32_t> held_since_ms_{};
    std::optional<uint32_t> met_since_ms_{};
    NoTx unmet_{NoTx::Address};
    NoTx shown_{NoTx::None};
    NoTx held_{NoTx::None};
    bool transmits_{false};
};

}

#endif
