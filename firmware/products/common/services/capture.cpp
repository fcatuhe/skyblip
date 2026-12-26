#include "products/common/services/capture.h"

#include <algorithm>

namespace skyblip::common {

comms::CaptureProfile capture_profile_of(diagnostics::Profile profile) {
    switch (profile) {
        case diagnostics::Profile::PowerRun: return comms::CaptureProfile::PowerRun;
        case diagnostics::Profile::FlightRun: return comms::CaptureProfile::FlightRun;
        case diagnostics::Profile::ModeS: return comms::CaptureProfile::ModeS;
        case diagnostics::Profile::Screen: return comms::CaptureProfile::Screen;
        case diagnostics::Profile::Full: break;
    }
    return comms::CaptureProfile::Full;
}

void order_capture(diagnostics::Recorder& recorder, comms::CaptureProfile profile) {
    switch (profile) {
        case comms::CaptureProfile::Full: recorder.arm(diagnostics::Profile::Full); return;
        case comms::CaptureProfile::PowerRun: recorder.arm(diagnostics::Profile::PowerRun); return;
        case comms::CaptureProfile::FlightRun:
            recorder.arm(diagnostics::Profile::FlightRun);
            return;
        case comms::CaptureProfile::ModeS: recorder.arm(diagnostics::Profile::ModeS); return;
        case comms::CaptureProfile::Screen: recorder.arm(diagnostics::Profile::Screen); return;
        case comms::CaptureProfile::Stop: recorder.disarm(); return;
    }
}

Status CaptureService::setup() {
    store_.open();
    return Status::Ok;
}

void CaptureService::tick(uint32_t now_ms) {
    if (context_.diagnostics.armed() && !open_) open(now_ms);
    if (open_) {
        if (!context_.diagnostics.armed() && stopped_ == bus::CaptureStop::None)
            stopped_ = bus::CaptureStop::Pilot;
        drain(now_ms);
        if (!context_.diagnostics.armed() && context_.diagnostics.queued() == 0) close(now_ms);
    }
    if (publish_due(now_ms)) publish(now_ms);
}

uint32_t CaptureService::due_in_ms(uint32_t now_ms) const {
    if (context_.diagnostics.queued() > 0 || (open_ && !context_.diagnostics.armed()))
        return runtime::kServicePassCeilingMs;
    return runtime::remaining_ms(now_ms - published_ms_, kPublishPeriodMs);
}

bool CaptureService::publish_due(uint32_t now_ms) const {
    const bus::CaptureState& published = context_.state.capture;
    if (!published_ || published.armed != open_ || published.stopped != stopped_) return true;
    return now_ms - published_ms_ >= kPublishPeriodMs;
}

void CaptureService::open(uint32_t now_ms) {
    stopped_ = bus::CaptureStop::None;
    if (!store_.available()) {
        context_.diagnostics.disarm();
        stopped_ = bus::CaptureStop::NoStorage;
        return;
    }
    session_id_ = store_.unused_session_id(context_.state.traffic_now_s(now_ms));
    opened_ms_ = now_ms;
    steady_records_ = 0;
    steady_written_ms_ = now_ms;
    open_ = true;
    ended_ = false;
    close_rotation_step_ = 0;
    lost_records_ = 0;
    recycled_records_ = 0;
    store_.begin_session(session_id_);
    record_boot(now_ms);
    record_config(now_ms);
}

void CaptureService::record_boot(uint32_t now_ms) {
    context_.diagnostics.record(boot_record(context_.instant(now_ms)));
}

void CaptureService::record_config(uint32_t now_ms) {
    context_.diagnostics.record(config_record(context_.instant(now_ms)));
}

diagnostics::Record CaptureService::boot_record(const diagnostics::Instant& at) const {
    diagnostics::Boot value{};
    value.capabilities = static_cast<uint32_t>(context_.roles.capabilities);
    ports::ImageVersion running{};
    if (context_.roles.dfu.running_version(running)) {
        value.firmware_build = running.build;
        value.firmware_revision = running.revision;
        value.firmware_major = running.major;
        value.firmware_minor = running.minor;
    }
    value.reset = config_.reset_reason();
    value.image_state = config_.image_state();
    value.profile = context_.diagnostics.profile();
    value.profile_recorded = true;
    return diagnostics::record_of(value, at);
}

diagnostics::Record CaptureService::config_record(const diagnostics::Instant& at) const {
    diagnostics::Config value{};
    value.address = context_.state.activation.address().value_or(0);
    settings_.describe(value);
    const ports::RfTransmitter transmitter = context_.roles.rf.transmitter();
    value.tx_power_dbm = transmitter.power_dbm;
    value.pa_rated_dbm = transmitter.pa_rated_dbm;
    return diagnostics::record_of(value, at);
}

bool CaptureService::close(uint32_t now_ms) {
    if (!ended_ && stopped_ != bus::CaptureStop::NoSectors && !announce_rotation_on_close(now_ms))
        return false;
    if (!write_end(now_ms)) return false;
    open_ = false;
    store_.end_session();
    store_.rebuild_index();
    return true;
}

bool CaptureService::announce_rotation_on_close(uint32_t now_ms) {
    for (;;) {
        lost_records_ += store_.take_lost_records();
        if (close_rotation_step_ == 0 && lost_records_ == 0) {
            if (store_.slots_left() > 0 || store_.spare_ready() ||
                !store_.room_beyond_this_sector())
                return true;
            store_.prepare_spare(now_ms);
            if (!store_.spare_ready()) return false;
            continue;
        }
        if (close_rotation_step_ == 0) {
            if (store_.slots_left() < kRotationRecords + 1 && !store_.room_beyond_this_sector())
                return true;
            if (store_.run_slots() >= kRotationRecords) {
                diagnostics::Gap gap{};
                gap.dropped = lost_records_;
                gap.total = context_.diagnostics.dropped() + recycled_records_ + lost_records_;
                gap.capacity = static_cast<uint16_t>(diagnostics::Recorder::kMaxRecords);
                const diagnostics::Instant at = context_.instant(now_ms);
                diagnostics::encode_record(diagnostics::record_of(gap, at), scratch_);
                diagnostics::encode_record(boot_record(at), scratch_ + size_t{kStoreRecordBytes});
                diagnostics::encode_record(config_record(at),
                                           scratch_ + 2 * size_t{kStoreRecordBytes});
                const Append wrote = store_.append(scratch_, kRotationRecords, now_ms);
                if (wrote == Append::Deferred) return false;
                if (wrote != Append::Ok) return true;
                recycled_records_ += lost_records_;
                lost_records_ = 0;
                continue;
            }
            diagnostics::Gap gap{};
            gap.dropped = lost_records_;
            gap.total = context_.diagnostics.dropped() + recycled_records_ + lost_records_;
            gap.capacity = static_cast<uint16_t>(diagnostics::Recorder::kMaxRecords);
            diagnostics::encode_record(diagnostics::record_of(gap, context_.instant(now_ms)),
                                       scratch_);
            const Append wrote = store_.append(scratch_, now_ms);
            if (wrote == Append::Deferred) return false;
            if (wrote != Append::Ok) return true;
            recycled_records_ += lost_records_;
            lost_records_ = 0;
            close_rotation_step_ = 1;
            continue;
        }
        const diagnostics::Instant at = context_.instant(now_ms);
        diagnostics::encode_record(close_rotation_step_ == 1 ? boot_record(at) : config_record(at),
                                   scratch_);
        const Append wrote = store_.append(scratch_, now_ms);
        if (wrote == Append::Deferred) return false;
        if (wrote != Append::Ok) {
            close_rotation_step_ = 0;
            return true;
        }
        close_rotation_step_ = close_rotation_step_ == 1 ? 2 : 0;
    }
}

bool CaptureService::write_end(uint32_t now_ms) {
    if (ended_) return true;
    diagnostics::End end{};
    end.records = store_.session_records();
    end.dropped = context_.diagnostics.dropped();
    diagnostics::encode_record(diagnostics::record_of(end, context_.instant(now_ms)), scratch_);
    if (store_.append(scratch_, now_ms) == Append::Deferred) return false;
    ended_ = true;
    return true;
}

void CaptureService::drain(uint32_t now_ms) {
    if (stopped_ == bus::CaptureStop::NoSectors) {
        close(now_ms);
        return;
    }
    uint32_t written = 0;
    while (context_.diagnostics.queued() > 0 && written < kDrainCeilingRecords) {
        const uint32_t run = next_run(kDrainCeilingRecords - written);
        if (run == 0) {
            stop_on_refusal(now_ms);
            return;
        }
        const int peeked = context_.diagnostics.peek(run_, static_cast<int>(run));
        if (peeked == 0) return;
        const uint32_t count = static_cast<uint32_t>(peeked);
        for (size_t i = 0; i < count; i++)
            diagnostics::encode_record(run_[i], scratch_ + i * size_t{kStoreRecordBytes});
        switch (store_.append(scratch_, count, now_ms)) {
            case Append::Deferred: return;
            case Append::NoSector: stop_on_refusal(now_ms); return;
            case Append::Fault: return;
            case Append::Ok: break;
        }
        for (uint32_t i = 0; i < count; i++) {
            context_.diagnostics.commit();
            count_toward_rate(run_[i].type, now_ms);
        }
        written += count;
        if (!announce_rotation(now_ms)) return;
    }
    if (context_.diagnostics.armed()) store_.prepare_spare(now_ms);
}

uint32_t CaptureService::next_run(uint32_t most) {
    const uint32_t queued = static_cast<uint32_t>(context_.diagnostics.queued());
    const uint32_t run = std::min({store_.run_slots(), most, queued});
    const uint32_t left = store_.slots_left();
    if (left > kTailSlotsReserved && run <= left - kTailSlotsReserved) return run;
    if (store_.room_beyond_this_sector()) return run;
    return left > kTailSlotsReserved ? left - kTailSlotsReserved : 0;
}

bool CaptureService::announce_rotation(uint32_t now_ms) {
    lost_records_ += store_.take_lost_records();
    if (lost_records_ == 0 || store_.run_slots() < kRotationRecords) return true;
    const bool fits_before_tail = store_.slots_left() >= kRotationRecords + kTailSlotsReserved;
    if (!fits_before_tail && !store_.room_beyond_this_sector()) return true;
    lost_records_ += store_.take_lost_records();
    diagnostics::Gap gap{};
    gap.dropped = lost_records_;
    gap.total = context_.diagnostics.dropped() + recycled_records_ + lost_records_;
    gap.capacity = static_cast<uint16_t>(diagnostics::Recorder::kMaxRecords);
    const diagnostics::Instant at = context_.instant(now_ms);
    diagnostics::encode_record(diagnostics::record_of(gap, at), scratch_);
    diagnostics::encode_record(boot_record(at), scratch_ + size_t{kStoreRecordBytes});
    diagnostics::encode_record(config_record(at), scratch_ + 2 * size_t{kStoreRecordBytes});
    if (store_.append(scratch_, kRotationRecords, now_ms) != Append::Ok) return false;
    recycled_records_ += lost_records_;
    lost_records_ = 0;
    return true;
}

void CaptureService::stop_on_refusal(uint32_t now_ms) {
    if (!write_gap(now_ms)) return;
    context_.diagnostics.disarm();
    stopped_ = bus::CaptureStop::NoSectors;
    close(now_ms);
}

bool CaptureService::write_gap(uint32_t now_ms) {
    if (store_.slots_left() < kTailSlotsReserved) return true;
    diagnostics::Gap gap{};
    gap.dropped = static_cast<uint32_t>(context_.diagnostics.queued());
    gap.total = context_.diagnostics.dropped() + gap.dropped;
    gap.capacity = static_cast<uint16_t>(diagnostics::Recorder::kMaxRecords);
    diagnostics::encode_record(diagnostics::record_of(gap, context_.instant(now_ms)), scratch_);
    return store_.append(scratch_, now_ms) != Append::Deferred;
}

void CaptureService::park(uint32_t now_ms) {
    if (!open_) return;
    context_.diagnostics.disarm();
    if (stopped_ == bus::CaptureStop::None) stopped_ = bus::CaptureStop::Pilot;
    while (context_.diagnostics.queued() > 0) {
        const uint32_t before = store_.session_records();
        drain(now_ms);
        if (store_.session_records() == before) break;
    }
    close(now_ms);
    publish(now_ms);
}

uint32_t CaptureService::growth_sectors() const {
    const RecordPool& pool = store_.pool();
    const uint32_t floor_sectors =
        store::flights_floor_sectors(flight::log_seconds_per_sector(pool.slots_per_sector()));
    const uint32_t flights = pool.allocator().owned(store::SectorOwner::Flights);
    const uint32_t from_flights = flights > floor_sectors ? flights - floor_sectors : 0;
    return pool.free_sectors() + from_flights + store_.sectors_owned();
}

uint32_t CaptureService::growth_slots() const {
    return growth_sectors() * store_.pool().slots_per_sector();
}

uint32_t CaptureService::keeps_s(diagnostics::Profile profile) const {
    return span_s(growth_slots(), diagnostics::Recorder::records_per_hour(profile));
}

void CaptureService::describe(comms::Diagnostics& out) const {
    const bus::CaptureState& state = context_.state.capture;
    out.capture_session = state.session_id;
    out.capture_records = state.records;
    out.capture_dropped = state.dropped;
    out.capture_sectors = state.sectors;
    out.capture_keeps_s = state.keeps_s;
    out.capture_takes_sectors = state.growth_sectors;
    out.capture_evicts_flights = state.evicted_flights;
    out.capture_keeps_full_s = keeps_s(diagnostics::Profile::Full);
    out.capture_keeps_power_run_s = keeps_s(diagnostics::Profile::PowerRun);
    out.capture_keeps_mode_s_s = config_.receives_adsb() ? keeps_s(diagnostics::Profile::ModeS) : 0;
}

uint32_t CaptureService::span_s(uint32_t slots, uint32_t records_per_hour) {
    if (records_per_hour == 0) return 0;
    return static_cast<uint32_t>(static_cast<uint64_t>(slots) *
                                 diagnostics::Recorder::kSecondsPerHour / records_per_hour);
}

void CaptureService::count_toward_rate(diagnostics::Type type, uint32_t now_ms) {
    if (!diagnostics::recurs(type)) return;
    steady_records_++;
    steady_written_ms_ = now_ms;
}

uint32_t CaptureService::records_per_hour() const {
    const uint32_t measured = measured_records_per_hour();
    return measured != 0 ? measured
                         : diagnostics::Recorder::records_per_hour(context_.diagnostics.profile());
}

uint32_t CaptureService::measured_records_per_hour() const {
    if (!open_) return 0;
    const uint32_t span_ms = steady_written_ms_ - opened_ms_;
    if (span_ms == 0) return 0;
    return static_cast<uint32_t>(static_cast<uint64_t>(steady_records_) *
                                 diagnostics::Recorder::kMillisecondsPerHour / span_ms);
}

void CaptureService::publish(uint32_t now_ms) {
    published_ = true;
    published_ms_ = now_ms;
    bus::CaptureState& out = context_.state.capture;
    const RecordPool& pool = store_.pool();
    out.available = store_.available();
    out.armed = open_;
    out.stopped = stopped_;
    out.session_id = session_id_;
    out.records = store_.session_records();
    out.dropped = context_.diagnostics.dropped();
    out.sectors = store_.sectors_owned();
    out.pool_sectors = pool.sector_count();
    out.faults = pool.faults();
    out.unreadable_sectors = pool.unreadable_sectors();

    const uint32_t growth = growth_sectors();
    out.growth_sectors = growth;
    const uint32_t floor_sectors =
        store::flights_floor_sectors(flight::log_seconds_per_sector(pool.slots_per_sector()));
    const uint32_t flights = pool.allocator().owned(store::SectorOwner::Flights);
    out.evicted_flights =
        flights_.sessions_within(flights > floor_sectors ? flights - floor_sectors : 0);
    out.keeps_s = span_s(growth * pool.slots_per_sector(), records_per_hour());
}

}
