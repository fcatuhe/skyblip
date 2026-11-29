#include "core/gnss/nmea.h"
#include "products/skyblip_go/services/radio.h"

namespace skyblip::go {

void RadioService::judge_transmit(uint32_t now_ms) {
    const model::Ownship& own = context_.state.own;
    const timing::ClockState& clock = context_.state.clock;
    timing::Requirements met{};
    met.address = context_.state.activation.address().has_value();
    met.radio = radio_answers(now_ms);
    met.receiver = receiver_holds_rate();
    met.fix = own.fix_valid;
    met.settled = own.tx_settled;
    met.utc = own.utc_valid;
    met.pps = timing::pps_fresh(clock);
    met.positions = positions_flow();
    context_.state.transmit.judge(met, now_ms);
    if (!context_.state.transmit.transmits()) positions_held_since_ms_.reset();
    if (transmitted_ && !context_.state.transmit.transmits()) withdraw_carried();
    transmitted_ = context_.state.transmit.transmits();
}

void RadioService::hold_position() {
    position_held_ms_ = context_.roles.clock.milliseconds();
    if (!positions_held_since_ms_) positions_held_since_ms_ = position_held_ms_;
}

bool RadioService::positions_flow() const {
    return !positions_held_since_ms_ || position_held_ms_ - *positions_held_since_ms_ <=
                                            timing::TransmitGate::kPositionsHeldCeilingMs;
}

void RadioService::withdraw_carried() {
    Armed* const dwells[] = {&current_dwell_, next_armed_ ? &next_dwell_ : nullptr};
    for (Armed* dwell : dwells) {
        if (dwell == nullptr) continue;
        for (const Payload payload : kEveryPayload)
            if (dwell->carries(payload) &&
                context_.roles.rf.withdraw(dwell->at(payload)) == Status::Ok)
                dwell->drop(payload);
    }
}

bool RadioService::radio_answers(uint32_t now_ms) {
    const bool asked = context_.state.activation.address().has_value();
    if (!asked || !dwell_started_ms_) dwell_started_ms_ = now_ms;
    if (!asked || !channel_read_ms_) channel_read_ms_ = now_ms;
    const std::optional<uint32_t> oldest = dwells_refused_ms_[kRadioRefusalSamples - 1];
    const bool refused = oldest && now_ms - *oldest <= kRadioAnswerMaxAgeMs;
    return !refused && now_ms - *dwell_started_ms_ <= kRadioAnswerMaxAgeMs &&
           now_ms - *channel_read_ms_ <= kRadioAnswerMaxAgeMs;
}

bool RadioService::receiver_holds_rate() const {
    const model::Ownship& own = context_.state.own;
    const std::optional<int32_t> quarter_ms = gnss::named_quarter_ms(own.utc_ms);
    const bool on_half = quarter_ms && *quarter_ms % 500 == 0;
    return context_.roles.gnss.health().rate_held && on_half;
}

}
