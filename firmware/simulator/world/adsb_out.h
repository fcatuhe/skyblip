#ifndef SKYBLIP_SIMULATOR_WORLD_ADSB_OUT_H
#define SKYBLIP_SIMULATOR_WORLD_ADSB_OUT_H

#include <cstdint>

#include "protocols/adsb/message.h"
#include "protocols/adsb/squitter.h"

namespace skyblip::simulator {

constexpr uint8_t kAdsbPreambleAir[2] = {0xA1, 0x40};

struct AdsbAir {
    uint8_t chips[sizeof(kAdsbPreambleAir) + adsb::kFrameChipBytes + 1]{};
};

inline AdsbAir mode_s_air(const adsb::Squitter& frame) {
    AdsbAir air;
    air.chips[0] = kAdsbPreambleAir[0];
    air.chips[1] = kAdsbPreambleAir[1];
    adsb::chips_of(frame.bytes, air.chips + sizeof(kAdsbPreambleAir));
    return air;
}

inline AdsbAir adsb_air(adsb::Squitter frame) {
    adsb::seal(frame.bytes);
    return mode_s_air(frame);
}

}

#endif
