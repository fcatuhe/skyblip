#ifndef SKYBLIP_CORE_DIAGNOSTICS_RECORDER_H
#define SKYBLIP_CORE_DIAGNOSTICS_RECORDER_H

#include <cstdint>

#include "core/diagnostics/payload.h"
#include "core/diagnostics/profile.h"
#include "core/diagnostics/record.h"

namespace skyblip::diagnostics {

class Recorder {
   public:
    static constexpr int kMaxRecords = 64;

    static constexpr uint32_t kPeriodicRecordsPerSecond = 15;

    static constexpr uint32_t kSecondsPerHour = 3600;
    static constexpr uint32_t kMillisecondsPerHour = kSecondsPerHour * 1000;

    // TODO: fc 30nov26 a third of 50 sweeps a second, a guess until the first flight measures it
    static constexpr uint32_t kModeSRecordsPerSecond = 16;

    static constexpr uint32_t records_per_hour(Profile profile) {
        if (profile == Profile::ModeS) return kModeSRecordsPerSecond * kSecondsPerHour;
        return paced(profile)
                   ? kPowerRunRecordsPerPass * kMillisecondsPerHour / kPowerRunRecordPeriodMs
                   : kPeriodicRecordsPerSecond * kSecondsPerHour;
    }

    void arm(Profile profile = Profile::Full);
    void disarm();
    bool armed() const { return armed_; }
    Profile profile() const { return profile_; }

    bool record(const Record& record);
    bool record(const radio::Entry& entry);

    template <class Value>
    bool record(const Value& value, const Instant& at) {
        if (!armed_) return false;
        return push(record_of(value, at));
    }

    bool peek(Record& out);
    int peek(Record* out, int most);
    void commit();

    int queued() const { return count_; }
    uint32_t written() const { return written_; }
    uint32_t dropped() const { return dropped_; }

   private:
    bool push(const Record& record);
    void store(const Record& record);
    void note_drop(const Record& record);
    void flush_gap();
    bool full() const { return count_ == kMaxRecords; }

    Record ring_[kMaxRecords]{};
    Instant gap_from_{};
    Instant gap_to_{};
    uint32_t gap_dropped_{0};
    uint32_t written_{0};
    uint32_t dropped_{0};
    int head_{0};
    int count_{0};
    Profile profile_{Profile::Full};
    bool armed_{false};
};

}

#endif
