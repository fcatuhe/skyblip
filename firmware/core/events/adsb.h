#ifndef SKYBLIP_CORE_EVENTS_ADSB_H
#define SKYBLIP_CORE_EVENTS_ADSB_H

#include <array>
#include <cstdint>

#include "protocols/adsb/message.h"

namespace skyblip::events {

struct AdsbFrame {
    uint64_t at_us;
    int8_t rssi_dbm;
    uint16_t rssi_high_raw;
    uint16_t rssi_avg_raw;
    uint8_t lqi_raw;
    uint8_t frames_in_read;
    bool rssi_valid;
    bool repaired;
    std::array<uint8_t, adsb::kFrameBytes> bytes;
};

constexpr uint32_t kAdsbDesignAircraft = 100;
constexpr uint32_t kAdsbSquittersPerAircraftE1 = 62;
// TODO: fc 11nov26 a drain window chosen and not yet measured, until the #169 bench reads the drops
constexpr uint32_t kAdsbQueueDrainWindowMs = 100;
constexpr int kAdsbLoadFrames = static_cast<int>(kAdsbDesignAircraft * kAdsbSquittersPerAircraftE1 *
                                                 kAdsbQueueDrainWindowMs / 10000);
constexpr int kAdsbQueueFrames = 64;
static_assert(kAdsbQueueFrames >= kAdsbLoadFrames && kAdsbQueueFrames < 2 * kAdsbLoadFrames);

}

#endif
