#include "core/comms/timing_report.h"

#include "core/comms/link_registry.h"

namespace skyblip::comms {

namespace {

constexpr int kBuckets = timing::SlotTimingStatistics::kBuckets;

ReportSchema timing_schema() {
    return ReportSchema{link::Command::Timing, link::timing_key::kPart, link::timing_key::kMore};
}

}

TimingReport::TimingReport(const timing::SlotTimingStatistics& statistics)
    : pager_(timing_schema()) {
    namespace key = link::timing_key;
    uint32_t pps[kBuckets];
    uint32_t dwell[kBuckets];
    for (int i = 0; i < kBuckets; i++) {
        pps[i] = statistics.pps_bucket(i);
        dwell[i] = statistics.dwell_bucket(i);
    }
    pager_.add_array(key::kPpsUs, pps, kBuckets);
    pager_.add_integer(key::kPpsWorstUs, statistics.pps_worst_us());
    pager_.add_unsigned(key::kPpsSamples, statistics.pps_samples());
    pager_.add_array(key::kDwellUs, dwell, kBuckets);
    pager_.add_integer(key::kDwellWorstUs, statistics.dwell_worst_us());
    pager_.add_unsigned(key::kDwellSamples, statistics.dwell_samples());
    pager_.add_unsigned(key::kHoldoverEvents, statistics.holdover_events());
    pager_.add_unsigned(key::kMissed, statistics.missed());
    pager_.add_unsigned(key::kRefused, statistics.refused());
    pager_.add_unsigned(key::kSwitchHopUs, statistics.switch_hop_us());
    pager_.add_unsigned(key::kSwitchToOBandUs, statistics.switch_to_o_band_us());
    pager_.add_unsigned(key::kSwitchToMBandUs, statistics.switch_to_m_band_us());
    pager_.add_unsigned(key::kLateDwells, statistics.late_dwells());
}

}
