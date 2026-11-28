#include "core/flight/log_session.h"

#include "core/model/ownship.h"

namespace skyblip::flight {

void LogSession::push(const LogRecord& record) {
    if (count_ == kLogPreTakeoffRecords) {
        head_ = (head_ + 1) % kLogPreTakeoffRecords;
        count_--;
        if (open_ || closing_) dropped_++;
        if (to_flush_ > 0) to_flush_--;
    }
    Held& held = ring_[(head_ + count_) % kLogPreTakeoffRecords];
    held.utc_s = record.utc_s;
    encode_log_fix_body(record, held.body);
    count_++;
}

bool LogSession::peek(uint32_t base_utc_s, uint8_t* out) {
    if (!open_ && to_flush_ == 0) {
        closing_ = false;
        return false;
    }
    if (count_ == 0) {
        closing_ = false;
        return false;
    }
    seal_log_fix(ring_[head_].body, ring_[head_].utc_s, base_utc_s, out);
    return true;
}

void LogSession::commit() {
    if (count_ == 0) return;
    head_ = (head_ + 1) % kLogPreTakeoffRecords;
    count_--;
    if (to_flush_ > 0) to_flush_--;
    if (!open_ && to_flush_ == 0) closing_ = false;
}

void LogSession::reset() {
    head_ = 0;
    count_ = 0;
    to_flush_ = 0;
    session_id_ = 0;
    sampled_ = false;
    open_ = false;
    closing_ = false;
}

bool LogSession::flying(const model::Ownship& own, bool rolling, uint32_t now_ms) {
    if (airborne(own.flight_state)) return true;
    if (!flies_at_no_ground_speed(own.aircraft_category)) return false;
    if (rolling) {
        last_rolled_ms_ = now_ms;
        return true;
    }
    return open_ && now_ms - last_rolled_ms_ < kLogStillHoldMs;
}

LogAction LogSession::update(const model::Ownship& own, bool rolling, uint32_t now_ms) {
    const bool in_flight = flying(own, rolling, now_ms);
    const bool usable = own.fix_valid && own.utc_valid;

    if (open_ && !in_flight) {
        if (usable) {
            LogRecord last = log_record_from(own);
            last.session_end = true;
            push(last);
        }
        open_ = false;
        closing_ = true;
        to_flush_ = count_;
        return LogAction::CloseSession;
    }

    if (!usable) return LogAction::Idle;
    if (sampled_ && (now_ms - last_sample_ms_ < kLogRecordPeriodMs || own.utc_s == last_sample_s_))
        return LogAction::Idle;
    last_sample_ms_ = now_ms;
    last_sample_s_ = own.utc_s;
    sampled_ = true;

    const LogRecord record = log_record_from(own);
    if (closing_) return LogAction::Idle;
    if (!in_flight && !open_) {
        push(record);
        return LogAction::Idle;
    }

    if (!open_) {
        push(record);
        session_id_ = ring_[head_].utc_s;
        open_ = true;
        closing_ = false;
        return LogAction::OpenSession;
    }

    push(record);
    return LogAction::AppendRecord;
}

void LogRing::configure(uint32_t sector_count, uint32_t slots_per_sector) {
    sector_count_ = sector_count;
    slots_per_sector_ = slots_per_sector;
    rewind();
}

void LogRing::rewind() {
    sector_ = 0;
    slot_ = 0;
}

void LogRing::restore(uint32_t sector, uint32_t slot) {
    sector_ = sector;
    slot_ = slot;
}

}
