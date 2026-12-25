#ifndef SKYBLIP_CORE_UPLINK_BAND_O_H
#define SKYBLIP_CORE_UPLINK_BAND_O_H

#include <algorithm>
#include <cstdint>

#include "protocols/adsl/physical.h"
#include "protocols/adsl/uplink.h"

namespace skyblip::uplink {

constexpr uint32_t kBandOLowHz = 869400000;
constexpr uint32_t kBandOHighHz = 869650000;
constexpr uint32_t kBandOErpCeilingMw = 500;
constexpr int8_t kBandOErpCeilingDbm = 27;
constexpr uint32_t kBandODutyCyclePermille = 100;

static_assert(adsl::kOBandHz - adsl::kUplinkChannelBandwidthHz / 2 >= kBandOLowHz &&
                  adsl::kOBandHz + adsl::kUplinkChannelBandwidthHz / 2 <= kBandOHighHz,
              "the HDR channel fills the band and stays inside it");

constexpr int8_t conducted_power_dbm(int32_t antenna_gain_centi_dbd, int32_t cable_loss_centi_db,
                                     int8_t radio_ceiling_dbm) {
    const int64_t allowed_centi_dbm = int64_t{kBandOErpCeilingDbm} * 100 -
                                      int64_t{antenna_gain_centi_dbd} +
                                      int64_t{cable_loss_centi_db};
    const int64_t whole_dbm = allowed_centi_dbm / 100 - (allowed_centi_dbm % 100 < 0 ? 1 : 0);
    return static_cast<int8_t>(
        std::clamp<int64_t>(whole_dbm, INT8_MIN, int64_t{radio_ceiling_dbm}));
}

}

#endif
