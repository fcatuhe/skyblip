#ifndef SKYBLIP_CORE_COMMS_TIMING_REPORT_H
#define SKYBLIP_CORE_COMMS_TIMING_REPORT_H

#include "core/comms/report_pager.h"
#include "core/timing/slot_timing_statistics.h"

namespace skyblip::comms {

constexpr int kTimingFrameBytes = 384;

class TimingReport {
   public:
    explicit TimingReport(const timing::SlotTimingStatistics& statistics);

    bool exhausted() const { return pager_.exhausted(); }
    bool fits(int payload_bytes) const { return pager_.fits(payload_bytes); }
    int next_frame(int payload_bytes, uint8_t* out, int capacity) {
        return pager_.next_frame(payload_bytes, out, capacity);
    }

   private:
    static constexpr int kMaxFields = 13;
    static constexpr int kMaxValues = 2 * timing::SlotTimingStatistics::kBuckets;

    ReportPager<kMaxFields, kMaxValues> pager_;
};

}

#endif
