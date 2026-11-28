#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_RADIO_PROTOCOLS_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_RADIO_PROTOCOLS_H

#include "core/comms/radio_protocols.h"

namespace skyblip::go {

inline constexpr comms::RadioProtocol kRadioProtocols[] = {comms::RadioProtocol::Adsl,
                                                           comms::RadioProtocol::Alptas};

}

#endif
