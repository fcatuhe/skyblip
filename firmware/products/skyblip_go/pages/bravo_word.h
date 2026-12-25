#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_BRAVO_WORD_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_BRAVO_WORD_H

#include "core/comms/peer.h"
#include "core/gnss/acquisition.h"
#include "products/skyblip_go/pairing.h"

namespace skyblip::go {

constexpr const char* kBravoRefusedWord = "UPDATE";

constexpr bool bravo_link_refused(BravoLink link) {
    return link == BravoLink::Narrow || link == BravoLink::Unsupported;
}

constexpr bool bravo_badge_lost(comms::BravoState state, BravoLink link) {
    return comms::lost(state) || bravo_link_refused(link);
}

inline const char* bravo_word(comms::BravoState state, BravoLink link) {
    if (state == comms::BravoState::Unpaired) return nullptr;
    if (link == BravoLink::Unsupported) return kBravoRefusedWord;
    if (link == BravoLink::Narrow) return "NO LINK";
    switch (state) {
        case comms::BravoState::Waiting:
        case comms::BravoState::LinkDown: return "NO LINK";
        case comms::BravoState::ReceiverDown: return "RX DOWN";
        case comms::BravoState::NoUtc:
        case comms::BravoState::WaitingUtc: return gnss::stage_name(gnss::Stage::Blind);
        case comms::BravoState::GpsOff:
        case comms::BravoState::WaitingGpsOff: return gnss::stage_name(gnss::Stage::Silent);
        case comms::BravoState::FindsFix: return gnss::stage_name(gnss::Stage::Solving);
        case comms::BravoState::Live:
        case comms::BravoState::CellLow:
        case comms::BravoState::Untimed:
        case comms::BravoState::Unpaired: break;
    }
    return nullptr;
}

}

#endif
