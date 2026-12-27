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
    if (!pair_requested_ && paired_tag_ == tag.value()) {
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
    if (pairing_side_ == PairingSide::Go) pairing_peer_ = channel_.claim().peer();
    acknowledge(true, link::Reason::Pair);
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
    if (!channel_.live(peer)) return;
    channel_.acknowledge_to(peer, verdict == link::Reason::Paired, verdict);
}

}
