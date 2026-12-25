#include "products/skypost/services/gnss.h"

#include <algorithm>

#include "core/units/units.h"
#include "protocols/common/geometry.h"
#include "runtime/tasks.h"

namespace skyblip::skypost {

namespace {

constexpr uint64_t kUtcCarryMaxAgeUs = uint64_t{timing::kPpsHoldoverMs} * 1000;

int32_t metres_of(int32_t millimetres) {
    return static_cast<int32_t>(
        wire::divide_rounded<int64_t>(millimetres, int64_t{kMillimetresPerMetre}));
}

}

void GnssService::take_pps(const PpsReading& pps, uint64_t now_us) {
    clock_.pps_locked = pps.locked;
    timing::take_edge(clock_, pps.edge_us, now_us);
    state_.pps_locked = timing::pps_fresh(clock_) && clock_.utc_valid && clock_.utc_s != 0;
}

void GnssService::apply(const gnss::GnssSolution& solution, uint32_t now_ms) {
    solved_ms_ = now_ms;
    clock_.utc_valid = solution.utc_valid;
    state_.fix_valid = solution.fix_valid;
    state_.fix_mode = solution.fix_mode;
    state_.satellites = solution.satellites;
    if (!solution.fix_valid) return;
    state_.geoid_separation_m = metres_of(solution.geoid_separation_mm);
    const int32_t known_altitude_m = state_.position ? state_.position->altitude_m : 0;
    state_.position = uplink::StationPosition{
        solution.latitude_1e7, solution.longitude_1e7,
        solution.altitude_hae_valid ? metres_of(solution.altitude_hae_mm) : known_altitude_m};
    name_the_edge(solution, now_ms);
}

void GnssService::tick(uint32_t now_ms) {
    if (now_ms - solved_ms_ <= kFixStaleMs) return;
    state_.fix_valid = false;
    state_.satellites = 0;
    clock_.utc_valid = false;
}

void GnssService::name_the_edge(const gnss::GnssSolution& solution, uint32_t now_ms) {
    const uint32_t since_edge_ms =
        now_ms - static_cast<uint32_t>(clock_.pps_edge_us / kMillisecondsPerSecond);
    const uint32_t ceiling_ms = std::max<uint32_t>(
        gnss::kSolutionLatencyCeilingMs, solution.delivery_ms + runtime::kServicePassCeilingMs);
    if (!solution.utc_valid || !clock_.pps_locked || solution.backlogged ||
        gnss::named_quarter_ms(solution.utc_ms) != 0 || since_edge_ms >= ceiling_ms)
        return;

    const bool disputed = clock_.utc_s != 0 && clock_.utc_s != solution.utc_s;
    const bool confirmed = disputed_utc_s_ != 0 && clock_.pps_edge_us > disputed_edge_us_ &&
                           solution.utc_s == disputed_utc_s_ + 1;
    if (disputed && !confirmed) {
        disputed_utc_s_ = solution.utc_s;
        disputed_edge_us_ = clock_.pps_edge_us;
        return;
    }
    disputed_utc_s_ = 0;
    clock_.utc_s = solution.utc_s;
    clock_.utc_edge_us = clock_.pps_edge_us;
    clock_.utc_anchor_fixed = true;
}

std::optional<UtcInstant> GnssService::utc_at(uint64_t at_us) const {
    if (!clock_.utc_valid || clock_.utc_s == 0 || at_us < clock_.utc_edge_us) return std::nullopt;
    const uint64_t since_us = at_us - clock_.utc_edge_us;
    if (since_us > kUtcCarryMaxAgeUs) return std::nullopt;
    const uint64_t since_ms = since_us / 1000;
    return UtcInstant{clock_.utc_s + static_cast<uint32_t>(since_ms / kMillisecondsPerSecond),
                      static_cast<int32_t>(since_ms % kMillisecondsPerSecond)};
}

}
