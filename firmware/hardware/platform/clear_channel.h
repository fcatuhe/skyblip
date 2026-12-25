#ifndef SKYBLIP_HARDWARE_PLATFORM_CLEAR_CHANNEL_H
#define SKYBLIP_HARDWARE_PLATFORM_CLEAR_CHANNEL_H

#include <cstdint>

#include "core/events/rf.h"
#include "core/model/band.h"
#include "core/timing/channel.h"
#include "core/uplink/band_o.h"
#include "core/util/result.h"
#include "hardware/parts/sx1262/sx1262.h"
#include "ports/clock.h"
#include "ports/rf.h"
#include "protocols/adsl/uplink.h"
#include "protocols/common/en300220.h"

namespace skyblip::platform {

constexpr int32_t kCcaThresholdCentiDbm = timing::cca_threshold_centi_dbm(
    parts::sx1262::kAntennaGainCentiDbd, parts::sx1262::kFeedLossCentiDb);

constexpr int32_t band_o_cca_threshold_centi_dbm(int32_t antenna_gain_centi_dbd,
                                                 int32_t feed_loss_centi_db) {
    return en300220::cca_threshold_centi_dbm(adsl::kUplinkChannelBandwidthHz,
                                             uplink::kBandOErpCeilingMw, antenna_gain_centi_dbd) -
           feed_loss_centi_db;
}

constexpr uint64_t kTxStageLeadUs = 800;
constexpr uint64_t kTxStartupAllowanceUs = 400;
// TODO: fc 14nov26 a guess at the CCA reads' overrun, until a bench capture times them on nRF52
constexpr uint64_t kCcaOverrunUs = 300;
constexpr uint64_t kCcaLeadUs = kTxStageLeadUs + timing::PoliteAccess::kCcaWindowUs + kCcaOverrunUs;
static_assert(kCcaLeadUs <= timing::PoliteAccess::kCcaLeadUs &&
                  kCcaLeadUs - timing::PoliteAccess::kCcaWindowUs + kTxStartupAllowanceUs <
                      timing::PoliteAccess::kDeadTimeCeilingUs,
              "the assessment starts inside the dwell and ends inside the declared dead time");

struct Assessment {
    bool clear{false};
    bool level_valid{false};
    int8_t level_dbm{0};
    uint64_t ended_us{0};
};

template <class ReadLevel>
Assessment assess(bool receiving, ReadLevel read_level, const ports::Clock& clock,
                  int32_t threshold_centi_dbm = kCcaThresholdCentiDbm) {
    Assessment assessment{};
    if (receiving) {
        const Result<int8_t> level = read_level();
        assessment.level_valid = level.ok();
        assessment.level_dbm = level.value();
        assessment.clear = level.ok() && timing::channel_clear(level.value(), threshold_centi_dbm);
    }
    assessment.ended_us = clock.microseconds();
    return assessment;
}

inline bool within_dead_time(const Assessment& assessment, uint64_t now_us) {
    return now_us - assessment.ended_us <= timing::PoliteAccess::kDeadTimeCeilingUs;
}

inline events::RfEvent busy_report(const ports::RfBurst& burst, const Assessment& assessment,
                                   model::Band band, uint32_t frequency_hz, uint64_t at_us) {
    events::RfEvent busy{};
    busy.type = events::RfEventType::Busy;
    busy.band = band;
    busy.frequency_hz = frequency_hz;
    busy.rssi_dbm = assessment.level_dbm;
    busy.rssi_valid = assessment.level_valid;
    busy.at_us = at_us;
    busy.tx_at_us = burst.at_us;
    return busy;
}

}

#endif
