#ifndef SKYBLIP_HARDWARE_PLATFORM_ADSB_BATCH_H
#define SKYBLIP_HARDWARE_PLATFORM_ADSB_BATCH_H

#include <cstdint>
#include <cstring>

#include "core/bus/bus.h"
#include "core/events/adsb.h"
#include "hardware/parts/lr2021/lr2021.h"
#include "ports/adsb_receiver.h"

namespace skyblip::platform {

static_assert(parts::lr2021::kFifoFrameBytes == adsb::kFrameBytes);

constexpr size_t kAdsbBatchBytes =
    static_cast<size_t>(parts::lr2021::kFifoFrames) * parts::lr2021::kFifoFrameBytes;

inline uint8_t hand_over(const uint8_t* batch, const parts::Lr2021Event& event, uint64_t woke_us,
                         ports::AdsbReceiverStatistics& statistics, bus::AdsbQueue& out) {
    uint8_t sound = 0;
    for (uint8_t i = 0; i < event.frames; i++) {
        const bool newest = i + 1 == event.frames;
        events::AdsbFrame frame{};
        std::memcpy(frame.bytes.data(), batch + static_cast<size_t>(i) * adsb::kFrameBytes,
                    adsb::kFrameBytes);
        frame.at_us = woke_us;
        frame.rssi_valid = newest && event.rssi_valid;
        frame.rssi_dbm = frame.rssi_valid ? event.rssi_dbm : 0;
        if (frame.rssi_valid) {
            frame.rssi_high_raw = event.rssi_high_raw;
            frame.rssi_avg_raw = event.rssi_avg_raw;
            frame.lqi_raw = event.lqi_raw;
        }
        frame.frames_in_read = event.frames;
        const adsb::Screened screened =
            statistics.admit(frame.bytes.data(), frame.rssi_dbm, frame.rssi_valid, woke_us);
        frame.repaired = screened == adsb::Screened::Repaired;
        if (adsb::kept(screened)) (void)out.push(frame);
        if (screened == adsb::Screened::Squitter || screened == adsb::Screened::AllCall) sound++;
    }
    return sound;
}

}

#endif
