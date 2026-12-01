#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_BRAVO_WORD_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_BRAVO_WORD_H

#include "core/comms/peer.h"
#include "core/gnss/acquisition.h"
#include "products/skyblip_go/pairing.h"

namespace skyblip::go {

constexpr const char* kBravoRefusedWord = "UPDATE";

inline const char* bravo_word(comms::BravoState state, BravoLink link) {
    if (state == comms::BravoState::Unpaired) return nullptr;
    if (link == BravoLink::Narrow || link == BravoLink::Unsupported) return kBravoRefusedWord;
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
