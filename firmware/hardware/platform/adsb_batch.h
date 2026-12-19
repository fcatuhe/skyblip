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

inline void copy_radio_statistics(ports::AdsbReceiverStatistics& statistics,
                                  const parts::Lr2021& radio, const ports::ReceiverProbe& probe,
                                  uint32_t drains, uint32_t empty_wakes) {
    statistics.rearms = radio.rearms();
    statistics.resets = radio.resets();
    statistics.command_errors = radio.command_errors();
    statistics.device_errors = radio.device_errors();
    statistics.dropped = radio.fifo_drops();
    statistics.part_resets = radio.part_resets();
    statistics.drains = drains;
    statistics.empty_wakes = empty_wakes;
    statistics.busy_wait_us = radio.busy_wait_us();
    statistics.transactions = radio.transactions();
    statistics.framing_resyncs = radio.framing_resyncs();
    statistics.overflow_drops = radio.overflow_drops();
    statistics.resync_drops = radio.resync_drops();
    statistics.in_flight = radio.in_flight();
    statistics.split_counts = radio.split_counts();
    statistics.stranded_resyncs = radio.stranded_resyncs();
    statistics.short_resyncs = radio.short_resyncs();
    statistics.probe = probe;
}

}

#endif
