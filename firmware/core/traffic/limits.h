#ifndef SKYBLIP_CORE_TRAFFIC_LIMITS_H
#define SKYBLIP_CORE_TRAFFIC_LIMITS_H

#include <cstdint>

#include "protocols/adsb/assembly.h"

namespace skyblip::traffic {

constexpr int32_t kPlausibleRangeCeilingM = 30000;
constexpr int32_t kAdsbRangeCeilingM = adsb::kCprRangeCeilingM;
constexpr int32_t kRelayedRangeCeilingM = kAdsbRangeCeilingM;

constexpr int32_t kAdvisoryAltitudeM = 300;
constexpr int32_t kAdvisoryDistanceM = 3000;

constexpr int32_t kBearinglessAltitudeM = 610;

constexpr int32_t kRelayNormalRadiusM = 30000;
constexpr int32_t kRelayNormalCeilingM = 3000;
constexpr int32_t kRelayWideRadiusM = 100000;
constexpr int32_t kRelayWideCeilingM = 10000;

static_assert(kAdvisoryDistanceM < kPlausibleRangeCeilingM,
              "advisory distance must fit inside the direct radio range ceiling");
static_assert(kPlausibleRangeCeilingM <= kRelayedRangeCeilingM,
              "relayed uplink range must be at least as wide as direct radio range");
static_assert(kRelayedRangeCeilingM <= kAdsbRangeCeilingM,
              "relayed uplink range must not exceed the ADS-B range ceiling");
static_assert(kRelayNormalRadiusM < kRelayWideRadiusM && kRelayNormalCeilingM < kRelayWideCeilingM,
              "wide relay mode must reach farther and higher than normal mode");
static_assert(kRelayWideRadiusM <= kRelayedRangeCeilingM,
              "Go must accept targets relayed across the full wide-mode station radius");

}

#endif
