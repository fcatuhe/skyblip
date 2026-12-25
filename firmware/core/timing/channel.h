#ifndef SKYBLIP_CORE_TIMING_CHANNEL_H
#define SKYBLIP_CORE_TIMING_CHANNEL_H

#include <cstdint>

#include "protocols/adsl/physical.h"
#include "protocols/adsl/transmit.h"
#include "protocols/common/en300220.h"

namespace skyblip::timing {

struct PoliteAccess {
    static constexpr uint32_t kCcaWindowUs = 200;
    static constexpr uint32_t kDeadTimeCeilingUs = 2000;
    static constexpr uint32_t kDeferralUnitUs = adsl::kAirTimeMs * 1000;
    static constexpr uint32_t kDeferralUnits = 50;
    static constexpr uint32_t kDeferralFloorUs = adsl::kMBandBackoff.floor_us;
    static constexpr uint32_t kDeferralCeilingUs = kDeferralUnits * kDeferralUnitUs;
    static constexpr uint32_t kTransmissionCeilingUs = adsl::kAirTimeMs * 1000;
    static constexpr uint32_t kSameFrequencyOffFloorMs = en300220::kSameFrequencyOffFloorMs;
    static constexpr uint32_t kCcaLeadUs = kCcaWindowUs + kDeadTimeCeilingUs;
};

static_assert(PoliteAccess::kCcaWindowUs >= en300220::kCcaIntervalFloorUs &&
                  PoliteAccess::kDeadTimeCeilingUs <= en300220::kDeadTimeCeilingUs &&
                  PoliteAccess::kDeferralFloorUs >= PoliteAccess::kCcaWindowUs &&
                  PoliteAccess::kDeferralFloorUs >= en300220::kDeferralFloorUs &&
                  PoliteAccess::kTransmissionCeilingUs <= en300220::kTransmissionCeilingMs * 1000,
              "EN 300 220-1 Table 48 bounds every declared parameter");
static_assert(PoliteAccess::kDeferralFloorUs % PoliteAccess::kDeferralUnitUs == 0 &&
                  PoliteAccess::kDeferralFloorUs <= PoliteAccess::kDeferralCeilingUs &&
                  PoliteAccess::kDeferralCeilingUs <= adsl::kMBandBackoff.ceiling_us,
              "ADS-L §C.2's backoff interval bounds the declared deferral");

constexpr int32_t cca_threshold_centi_dbm(int32_t antenna_gain_centi_dbd,
                                          int32_t feed_loss_centi_db) {
    return en300220::cca_threshold_centi_dbm(adsl::kMBandChannelBandwidthHz,
                                             en300220::kBandMErpCeilingMw, antenna_gain_centi_dbd) -
           feed_loss_centi_db;
}

inline bool channel_clear(int8_t level_dbm, int32_t threshold_centi_dbm) {
    return en300220::channel_clear(int32_t{level_dbm} * 100, threshold_centi_dbm);
}

class NoiseFloor {
   public:
    static constexpr int8_t kSeedDbm = -105;
    static constexpr int32_t kWeightPercent = 5;

    void sample(int8_t rssi_dbm);

    int8_t level_dbm() const;
    uint32_t samples() const { return samples_; }

   private:
    int32_t level_centi_dbm_{static_cast<int32_t>(kSeedDbm) * 100};
    uint32_t samples_{0};
};

class ChannelLevel {
   public:
    static constexpr uint32_t kWindowUs = PoliteAccess::kCcaWindowUs;
    static constexpr uint8_t kSamples = 9;
    static constexpr uint32_t kSampleSpacingUs = kWindowUs / (kSamples - 1);
    static constexpr uint8_t kMaxSamples = 16;
    static_assert(kSamples >= 2 && kSamples <= kMaxSamples, "a window is at least two readings");
    static_assert(kSampleSpacingUs * (kSamples - 1) >= kWindowUs,
                  "the window is shorter than the interval the figure came from");

    static int8_t mean_dbm(const int8_t* samples, uint8_t count);
};

class AirTime {
   public:
    static constexpr uint32_t kWindowMs = en300220::kDutyCycleWindowMs;
    static constexpr uint8_t kBuckets = 60;
    static constexpr uint32_t kBucketMs = kWindowMs / kBuckets;
    static constexpr uint32_t kLimitPermille = en300220::kBandMDutyCyclePermille;
    static constexpr uint32_t kBudgetMs = kWindowMs / 1000 * kLimitPermille;

    explicit AirTime(uint32_t limit_permille = kLimitPermille) : limit_permille_(limit_permille) {}

    uint32_t limit_permille() const { return limit_permille_; }
    uint32_t budget_ms() const { return kWindowMs / 1000 * limit_permille_; }

    void spend(uint32_t now_ms, uint32_t air_ms);

    uint32_t window_ms(uint32_t now_ms) const;
    uint32_t permille(uint32_t now_ms) const { return window_ms(now_ms) * 1000u / kWindowMs; }
    bool may_spend(uint32_t now_ms, uint32_t air_ms) const {
        return window_ms(now_ms) + air_ms <= budget_ms();
    }

    uint32_t bursts() const { return bursts_; }
    uint32_t total_ms() const { return total_ms_; }

   private:
    uint32_t limit_permille_;
    uint32_t bucket_ms_[kBuckets]{};
    uint32_t head_start_ms_{0};
    uint8_t head_{0};
    bool started_{false};
    uint32_t bursts_{0};
    uint32_t total_ms_{0};
};

}

#endif
