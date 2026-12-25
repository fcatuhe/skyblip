#include "core/timing/transmit_gate.h"

namespace skyblip::timing {
namespace {
bool marked(NoTx reason) { return reason != NoTx::Fix && reason != NoTx::Utc; }
}

void TransmitGate::judge(const Requirements& met, uint32_t now_ms) {
    met_ = met;
    if (met.fix && !first_fix_ms_) first_fix_ms_ = now_ms;
    unmet_ = first_unmet(met);
    transmits_ = (unmet_ == NoTx::None || unmet_ == NoTx::Held) && met.settled;
    if (unmet_ == NoTx::None) {
        unmet_since_ms_.reset();
        held_since_ms_.reset();
        if (!met_since_ms_) met_since_ms_ = now_ms;
    } else {
        met_since_ms_.reset();
        if (!held_since_ms_) held_since_ms_ = now_ms;
        if (!marked(unmet_))
            unmet_since_ms_.reset();
        else if (!unmet_since_ms_)
            unmet_since_ms_ = now_ms;
    }
    shown_ = shown_now(now_ms);
    held_ = held_now(now_ms);
}

NoTx TransmitGate::shown_now(uint32_t now_ms) const {
    if (unmet_ == NoTx::None)
        return met_since_ms_ && now_ms - *met_since_ms_ >= kNoTxHoldMs ? NoTx::None : shown_;
    if (!marked(unmet_)) return NoTx::None;
    if (shown_ != NoTx::None) return unmet_;
    const bool held = unmet_since_ms_ && now_ms - *unmet_since_ms_ >= kNoTxHoldMs;
    return held && judged(now_ms) ? unmet_ : NoTx::None;
}

NoTx TransmitGate::held_now(uint32_t now_ms) const {
    if (unmet_ == NoTx::None)
        return met_since_ms_ && now_ms - *met_since_ms_ >= kNoTxHoldMs ? NoTx::None : held_;
    if (held_ != NoTx::None) return unmet_;
    const bool held = held_since_ms_ && now_ms - *held_since_ms_ >= kNoTxHoldMs;
    return held && judged(now_ms) ? unmet_ : NoTx::None;
}

bool TransmitGate::judged(uint32_t now_ms) const {
    if (unmet_ == NoTx::Address || unmet_ == NoTx::Radio) return true;
    return first_fix_ms_ && now_ms - *first_fix_ms_ >= kVerdictSettleMs;
}

NoTx first_unmet(const Requirements& met) {
    if (!met.address) return NoTx::Address;
    if (!met.radio) return NoTx::Radio;
    if (!met.receiver) return NoTx::Gnss;
    if (!met.fix) return NoTx::Fix;
    if (!met.utc) return NoTx::Utc;
    if (!met.pps) return NoTx::Pps;
    if (!met.positions) return NoTx::Held;
    return NoTx::None;
}

}
