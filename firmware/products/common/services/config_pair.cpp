#include <cstdint>

#include "core/util/cbor.h"
#include "products/common/services/config_service.h"

namespace skyblip::common {

void ConfigService::request_pairing(const cbor::Reader& frame) {
    if (in_flight()) {
        refuse(link::Reason::InFlight);
        return;
    }
    const bool authorized = trusted_browser() || wired_ground();
    if (pairing_side_ == PairingSide::Bravo && !authorized) {
        refuse(link::Reason::Untrusted);
        return;
    }
    const Result<uint32_t> tag = frame.read_unsigned(link::pair_key::kTag);
    if (!tag.ok()) {
        refuse(link::Reason::Invalid);
        return;
    }
    if (tag.value() > UINT16_MAX) {
        refuse(link::Reason::OutOfRange);
        return;
    }
    if (pairing_side_ == PairingSide::Go && !pair_requested_ && paired_confirmed_ &&
        paired_tag_ == tag.value()) {
        acknowledge(true, link::Reason::Paired);
        return;
    }
    if (authorized) {
        start_pairing(static_cast<uint16_t>(tag.value()));
        return;
    }
    staged_pair_tag_ = static_cast<uint16_t>(tag.value());
    stage(Pending::Pair, link::Reason::ConfirmPair);
    (void)format_pair_detail(prompt_detail_, staged_pair_tag_);
}

void ConfigService::start_pairing(uint16_t tag) {
    pair_requested_.reset();
    pairing_ended(link::Reason::Cancelled);
    pair_requested_ = tag;
    const events::Peer peer = channel_.claim().peer();
    if (pairing_side_ == PairingSide::Go) pairing_peer_ = peer;
    deliver_pairing_ack(peer, true, link::Reason::Pair);
}

std::optional<uint16_t> ConfigService::take_pair_request() {
    const std::optional<uint16_t> tag = pair_requested_;
    pair_requested_.reset();
    return tag;
}

void ConfigService::pairing_ended(link::Reason verdict) {
    if (!pairing_peer_ || pair_requested_) return;
    const events::Peer peer = *pairing_peer_;
    pairing_peer_.reset();
    deliver_pairing_ack(peer, verdict == link::Reason::Paired, verdict);
}

void ConfigService::deliver_pairing_ack(const events::Peer& peer, bool accepted,
                                        link::Reason reason) {
    if (!channel_.live(peer)) return;
    if (channel_.replying() || pairing_ack_count_ > 0) {
        if (pairing_ack_count_ < kMaxPairingAcks) {
            pairing_acks_[static_cast<size_t>(pairing_ack_count_++)] =
                PairingAck{peer, accepted, reason};
        } else {
            diagnostics_.link_drops++;
        }
        return;
    }
    channel_.acknowledge_to(peer, accepted, reason);
}

void ConfigService::flush_pairing_acks() {
    while (!channel_.replying() && pairing_ack_count_ > 0) {
        const PairingAck ack = pairing_acks_[0];
        for (int i = 1; i < pairing_ack_count_; i++)
            pairing_acks_[static_cast<size_t>(i - 1)] = pairing_acks_[static_cast<size_t>(i)];
        pairing_ack_count_--;
        if (!channel_.live(ack.peer)) continue;
        channel_.acknowledge_to(ack.peer, ack.accepted, ack.reason);
    }
}

void ConfigService::drop_pairing_acks_for(const events::Peer& peer) {
    int kept = 0;
    for (int i = 0; i < pairing_ack_count_; i++)
        if (!(pairing_acks_[static_cast<size_t>(i)].peer == peer))
            pairing_acks_[static_cast<size_t>(kept++)] = pairing_acks_[static_cast<size_t>(i)];
    pairing_ack_count_ = kept;
}

}
