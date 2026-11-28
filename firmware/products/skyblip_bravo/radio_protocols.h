#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_RADIO_PROTOCOLS_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_RADIO_PROTOCOLS_H

#include "core/comms/radio_protocols.h"

namespace skyblip::bravo {

inline constexpr comms::RadioProtocol kRadioProtocols[] = {comms::RadioProtocol::Adsb};

}

#endif
