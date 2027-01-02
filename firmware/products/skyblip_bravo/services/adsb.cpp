#include "products/skyblip_bravo/services/adsb.h"

#include <algorithm>
#include <iterator>

#include "core/events/stamp.h"
#include "core/protocol/adsb_observation.h"
#include "core/settings/address.h"
#include "products/skyblip_bravo/flash_window.h"
#include "protocols/adsb/message.h"

namespace skyblip::bravo {

void AdsbService::tick(uint32_t now_ms) {
    accrue_listening();
    bus::State& state = context_.state;
    const GateChoice gate = gate_.choose(state.own, now_ms);
    aircraft_address_ = gate_.aircraft_address(configured_aircraft_address_);
    state.traffic.set_own_reference(gate.own);
    state.traffic.set_aircraft_address(aircraft_address_);
    assembly_.set_own_address(aircraft_address_);
    const adsb::Reference here = reference(gate.own);
    events::AdsbFrame frame{};
    for (int heard = 0; heard < kFramesPerPassCeiling && frames_.pop(frame); heard++)
        hear(frame, here, gate.own, now_ms);
    if (on_ground())
        own_transponder_.tick(now_ms);
    else
        own_transponder_.forget();
    transponders_.age_out(now_ms);
    state.own_transponder = on_ground() ? own_transponder_.heard() : std::nullopt;
    assembly_.age_out(now_ms);
    const uint32_t now_s = state.traffic_now_s(now_ms);
    state.traffic.age_out(now_s);
    state.callsigns.age_out(now_s);
    hold_bearingless(gate.own, now_s, now_ms);
    record_second(gate, now_ms);
}

void AdsbService::hold_bearingless(const model::Ownship& own, uint32_t now_s, uint32_t now_ms) {
    traffic::BearinglessTable& bearingless = context_.state.bearingless;
    bearingless.set_aircraft_address(aircraft_address_);
    bearingless.set_own_reference(own);
    for (int slot = 0; slot < Transponders::kMaxTransponders; slot++) {
        const Transponders::Transponder& transponder = *transponders_.at(slot);
        if (Transponders::bearingless(transponder, aircraft_address_, context_.state.traffic,
                                      now_ms))
            bearingless.update(transponder.address, transponder.pressure_altitude_ft,
                               Transponders::altitude_at_s(transponder, now_s, now_ms), now_s);
    }
    bearingless.age_out(now_s);
}

void AdsbService::accrue_listening() {
    const uint64_t now_us = context_.roles.clock.microseconds();
    if (listening_) listened_us_ += now_us - accounted_us_;
    accounted_us_ = now_us;
    listening_ = receiver_.listening();
    context_.state.duty.rx_armed_ms = static_cast<uint32_t>(listened_us_ / 1000);
}

uint32_t AdsbService::crc() const { return crc_ + receiver_.statistics().parity_refused; }

uint32_t AdsbService::unsupported() const {
    return unsupported_ + receiver_.statistics().format_refused;
}

std::array<uint32_t, adsb::kDownlinkFormats> AdsbService::formats() const {
    const ports::AdsbReceiverStatistics statistics = receiver_.statistics();
    std::array<uint32_t, adsb::kDownlinkFormats> formats{};
    std::copy(std::begin(statistics.formats), std::end(statistics.formats), formats.begin());
    return formats;
}

uint32_t AdsbService::impossible_formats(const ports::AdsbReceiverStatistics& statistics) {
    uint32_t impossible = 0;
    for (const uint8_t format : kImpossibleFormats) impossible += statistics.formats[format];
    return impossible;
}

void AdsbService::record_second(const GateChoice& gate, uint32_t now_ms) {
    if (!context_.diagnostics.armed()) {
        recorded_ = false;
        return;
    }
    const ports::AdsbReceiverStatistics statistics = receiver_.statistics();
    fifo_peak_frames_ = std::max(fifo_peak_frames_, statistics.fifo_peak_frames);
    queue_peak_frames_ = std::max(queue_peak_frames_, statistics.queue_peak_frames);
    if (recorded_ && now_ms - recorded_ms_ < record_period_ms()) return;
    recorded_ = true;
    recorded_ms_ = now_ms;
    const diagnostics::Instant at = context_.instant(now_ms);
    context_.diagnostics.record(diagnostics::receiver_of(statistics, receiver_.listening()), at);
    context_.diagnostics.record(diagnostics::framing_of(statistics), at);
    diagnostics::Screening screening =
        diagnostics::screening_of(statistics, transponders_.unmatched());
    screening.fifo_peak_frames = fifo_peak_frames_;
    screening.queue_peak_frames = queue_peak_frames_;
    fifo_peak_frames_ = 0;
    queue_peak_frames_ = 0;
    context_.diagnostics.record(screening, at);
    context_.diagnostics.record(diagnostics::drain_of(statistics, repaired_, repairs_refused_), at);
    diagnostics::Reception reception{};
    reception.crc = crc_ + statistics.parity_refused;
    reception.unsupported = unsupported_ + statistics.format_refused;
    reception.folded = folded_;
    reception.positions = positions_;
    reception.capture_refused = capture_.refused();
    reception.aircraft = static_cast<uint32_t>(assembly_.count());
    reception.tracked = static_cast<uint32_t>(context_.state.traffic.count());
    reception.reference = gate.reference;
    reception.fix_valid = context_.state.own.fix_valid;
    reception.framing_resyncs = statistics.framing_resyncs;
    reception.impossible_formats = impossible_formats(statistics);
    context_.diagnostics.record(reception, at);
}

uint32_t AdsbService::record_period_ms() const {
    return context_.diagnostics.profile() == diagnostics::Profile::ModeS
               ? diagnostics::kModeSContextPeriodMs
               : kRecordPeriodMs;
}

uint32_t AdsbService::due_in_ms(uint32_t) const {
    if (!frames_.empty()) return 0;
    return events::kAdsbQueueDrainWindowMs - kFlashPassCeilingMs;
}

adsb::Reference AdsbService::reference(const model::Ownship& own) {
    adsb::Reference here{};
    if (!own.fix_valid) return here;
    here.position = {own.latitude_1e7, own.longitude_1e7};
    here.valid = true;
    return here;
}

void AdsbService::hear(const events::AdsbFrame& frame, const adsb::Reference& here,
                       const model::Ownship& own, uint32_t now_ms) {
    adsb::Message message{};
    const adsb::Reception reception{frame.at_us, frame.rssi_dbm, frame.rssi_valid};
    const Status status =
        status_of(adsb::receive(frame.bytes.data(), frame.bytes.size(), reception, message));
    const bool unread_squitter = status == Status::Unsupported && message.address_verified;
    if (status != Status::Ok) refuse(status);
    if (status != Status::Ok && !unread_squitter) return;
    if (frame.repaired) {
        if (!assembly_.holds(message.address, message.address_qualifier)) {
            repairs_refused_++;
            return;
        }
        repaired_++;
    }
    const bool icao = message.address_qualifier == adsb::AddressQualifier::Icao;
    if (icao && !transponders_.hear(message, now_ms)) return;
    if (!unread_squitter) {
        if (icao && on_ground()) own_transponder_.hear(message, now_ms);
        if (message.kind != adsb::Kind::AllCall && message.kind != adsb::Kind::Reply)
            fold(frame, message, here, now_ms);
    }
    (void)level_capture_.record(frame, message, own, aircraft_address_, now_ms);
}

void AdsbService::fold(const events::AdsbFrame& frame, const adsb::Message& message,
                       const adsb::Reference& here, uint32_t now_ms) {
    const bus::State& state = context_.state;
    const uint32_t now_s = state.traffic_now_s(now_ms);
    const events::Stamp received =
        events::stamp_of(frame.at_us, state.clock.pps_edge_us, state.clock.pps_locked, now_s);
    const uint32_t at_ms = static_cast<uint32_t>(frame.at_us / 1000);
    if (!protocol::adsb_fold(assembly_, message, at_ms, received, here, observation_)) return;
    folded_++;
    if (message.kind == adsb::Kind::Identification && message.identification.callsign_valid)
        context_.state.callsigns.learn(observation_.address_mapping_table, message.address,
                                       message.identification.callsign, now_s);
    (void)capture_.record(observation_, now_ms);
    if (!observation_.position_valid) return;
    if (traffic::age_s(observation_.received.at_s, now_s) > traffic::forget_s(observation_)) return;
    positions_++;
    context_.state.traffic.update(observation_, now_s);
}

void AdsbService::refuse(Status status) {
    if (status == Status::Unsupported) {
        unsupported_++;
    } else {
        crc_++;
    }
}

}
