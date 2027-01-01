#include "products/common/services/nmea.h"

#include <algorithm>
#include <cstring>

#include "core/events/link.h"
#include "core/flight/atmosphere.h"
#include "core/flight/extrapolate.h"
#include "core/model/ownship.h"
#include "core/protocol/nmea_out.h"
#include "core/timing/transmit.h"
#include "core/traffic/bearingless.h"
#include "protocols/common/geometry.h"

namespace skyblip::common {

namespace {

constexpr int32_t kHundredthCmPerFoot = 3048;
constexpr int32_t kHalfFootHundredthCm = kHundredthCmPerFoot / 2;

int32_t centimetres_to_feet(int32_t altitude_cm) {
    const int32_t hundredths = altitude_cm * 100;
    return (hundredths >= 0 ? hundredths + kHalfFootHundredthCm
                            : hundredths - kHalfFootHundredthCm) /
           kHundredthCmPerFoot;
}

constexpr uint16_t kHalfTurnDeg = 180;
constexpr int32_t kFullTurnDeg = 360;

int32_t signed_bearing(uint16_t clockwise_deg) {
    const int32_t bearing_deg = static_cast<int32_t>(clockwise_deg);
    return bearing_deg > kHalfTurnDeg ? bearing_deg - kFullTurnDeg : bearing_deg;
}

}

Status NmeaService::setup() {
    enabled_ = ports::has(context_.roles.capabilities, ports::Capability::Link);
    return Status::Ok;
}

bool NmeaService::listening() const {
    if (!enabled_) return false;
    return config_.link_up();
}

void NmeaService::tick(uint32_t now_ms) {
    if (!listening()) {
        cursor_ = 0;
        passed_once_ = false;
        sent_solution_ = false;
        sent_fix_valid_ = false;
        held_ = false;
        pass_bytes_ = pass_sent_ = resume_count_ = 0;
        return;
    }
    drain();
    note_whole_second(now_ms);
    if (passed_once_ && !pass_due(now_ms)) return;
    last_pass_ms_ = now_ms;
    passed_once_ = true;
    held_ = false;
    passed_second_s_ = landed_second_s_;
    run_pass(now_ms);
}

uint32_t NmeaService::due_in_ms(uint32_t now_ms) const {
    if (!listening()) return runtime::kServiceRestCeilingMs;
    if (!passed_once_ || pass_sent_ < pass_bytes_) return runtime::kServicePassCeilingMs;
    const uint32_t wait_ms = wait_for_pass_ms(now_ms);
    return wait_ms == 0 ? runtime::kServicePassCeilingMs : wait_ms;
}

void NmeaService::note_whole_second(uint32_t now_ms) {
    const model::Ownship& second = context_.state.own_second;
    if (!second.utc_valid || second.utc_s == landed_second_s_) return;
    landed_second_s_ = second.utc_s;
    landed_at_ms_ = now_ms;
}

bool NmeaService::pass_due(uint32_t now_ms) {
    if (wait_for_pass_ms(now_ms) > 0) return false;
    if (!context_.state.rf.dwell.burst_armed) return true;
    if (!held_) {
        held_ = true;
        held_since_ms_ = now_ms;
    }
    return now_ms - held_since_ms_ >= kPassDeferralCeilingMs;
}

uint32_t NmeaService::wait_for_pass_ms(uint32_t now_ms) const {
    const uint32_t since_ms = now_ms - last_pass_ms_;
    if (landed_second_s_ != passed_second_s_)
        return runtime::remaining_ms(since_ms, kPassGapFloorMs);
    const uint32_t cadence_ms = runtime::remaining_ms(since_ms, kMovingTargetRedrawPeriodMs);
    const model::Ownship& second = context_.state.own_second;
    if (!second.utc_valid) return cadence_ms;
    return std::max(cadence_ms,
                    runtime::remaining_ms(now_ms - landed_at_ms_,
                                          kMovingTargetRedrawPeriodMs + kWholeSecondWaitMs));
}

void NmeaService::run_pass(uint32_t now_ms) {
    const int negotiated = static_cast<int>(context_.roles.link.payload_bytes());
    payload_ = negotiated < ports::kMinimumLinkPayloadBytes ? ports::kMinimumLinkPayloadBytes
               : negotiated > kFrameBytes                   ? kFrameBytes
                                                            : negotiated;
    if (pass_sent_ < pass_bytes_) abandon_pass();
    pass_bytes_ = pass_sent_ = resume_count_ = 0;
    emit_status(now_ms);
    emit_ownship(now_ms);
    emit_altitude();
    emit_vario_and_battery();
    emit_targets(now_ms);
    drain();
}

void NmeaService::emit_status(uint32_t now_ms) {
    const comms::ResolvedOwnship resolved =
        context_.state.peer_own.resolve(context_.state.own, now_ms);
    const model::Ownship& own = resolved.own;
    const traffic::Target* threat = nullptr;
    traffic::AlarmAssessment worst{};
    traffic::Level worst_level = traffic::Level::None;
    int heard = 0;

    for (int slot = 0; slot < traffic::TrafficTable::kMaxTargets; slot++) {
        const traffic::Target* target = context_.state.traffic.at(slot);
        if (target == nullptr || !target->used) continue;
        heard++;
        const traffic::AlarmAssessment assessment =
            traffic::assess(own, target->observation, now_ms);
        if (!assessment.valid) continue;
        const bool higher = target->alarm_level > worst_level;
        const bool nearer =
            target->alarm_level == worst_level &&
            (threat == nullptr || assessment.relative_distance_m < worst.relative_distance_m);
        if (!higher && !nearer) continue;
        threat = target;
        worst = assessment;
        worst_level = target->alarm_level;
    }

    const bool transmitting = context_.state.transmit.on_air();
    const int length = threat != nullptr
                           ? protocol::format_pflau(
                                 sentence_, sizeof(sentence_), own, transmitting, heard,
                                 &threat->observation, traffic::to_number(worst_level),
                                 static_cast<int16_t>(signed_bearing(worst.relative_bearing_deg)),
                                 worst.relative_altitude_m, worst.relative_altitude_valid,
                                 worst.relative_distance_m)
                           : protocol::format_pflau(sentence_, sizeof(sentence_), own, transmitting,
                                                    heard, nullptr, 0, 0, 0, false, 0);
    write(sentence_, length);
}

void NmeaService::emit_ownship(uint32_t now_ms) {
    const comms::ResolvedOwnship resolved =
        context_.state.peer_own.resolve(context_.state.own, now_ms);
    if (resolved.source == comms::OwnshipSource::Peer) {
        const model::Ownship& peer = resolved.own;
        if (!peer.utc_valid) return;
        const bool changed = !sent_solution_ || !sent_fix_valid_ || peer.utc_s != sent_utc_s_ ||
                             peer.utc_ms != sent_utc_ms_;
        if (!changed) return;
        write(sentence_, protocol::format_gprmc(sentence_, sizeof(sentence_), peer));
        write(sentence_, protocol::format_gpgga(sentence_, sizeof(sentence_), peer));
        write(sentence_, protocol::format_gpgsa(sentence_, sizeof(sentence_), peer));
        if (peer.utc_ms == 0) sent_second_s_ = peer.utc_s;
        sent_solution_ = true;
        sent_fix_valid_ = true;
        sent_utc_s_ = peer.utc_s;
        sent_utc_ms_ = peer.utc_ms;
        return;
    }
    const model::Ownship* solution = unsent_solution();
    if (solution == nullptr) return;
    write(sentence_, protocol::format_gprmc(sentence_, sizeof(sentence_), *solution));
    write(sentence_, protocol::format_gpgga(sentence_, sizeof(sentence_), *solution));
    write(sentence_, protocol::format_gpgsa(sentence_, sizeof(sentence_), *solution));
    if (solution == &context_.state.own_second) sent_second_s_ = solution->utc_s;
    sent_solution_ = true;
    sent_fix_valid_ = solution->fix_valid;
    sent_utc_s_ = solution->utc_s;
    sent_utc_ms_ = solution->utc_ms;
}

const model::Ownship* NmeaService::unsent_solution() const {
    const model::Ownship& second = context_.state.own_second;
    if (second.utc_valid && (!sent_solution_ || second.utc_s != sent_second_s_)) return &second;
    const model::Ownship& newest = context_.state.own;
    if (newest.utc_valid && (!sent_solution_ || newest.utc_s != sent_utc_s_ ||
                             newest.utc_ms != sent_utc_ms_ || newest.fix_valid != sent_fix_valid_))
        return &newest;
    return nullptr;
}

void NmeaService::emit_altitude() {
    if (!context_.state.barometer.active) return;
    const int32_t altitude_cm = flight::pressure_to_altitude_cm(
        wire::divide_rounded<uint32_t>(context_.state.barometer.pressure_mpa, 1000));
    write(sentence_,
          protocol::format_pgrmz(sentence_, sizeof(sentence_), centimetres_to_feet(altitude_cm)));
}

void NmeaService::emit_vario_and_battery() {
    const model::Ownship& own = context_.state.own;
    protocol::Lk8Ex1 vario{};

    if (context_.state.barometer.active) {
        vario.pressure_pa =
            wire::divide_rounded<uint32_t>(context_.state.barometer.pressure_mpa, 1000);
        vario.pressure_valid = true;
        vario.altitude_m =
            wire::divide_rounded(flight::pressure_to_altitude_cm(wire::divide_rounded<uint32_t>(
                                     context_.state.barometer.pressure_mpa, 1000)),
                                 100);
        vario.altitude_valid = true;
    }

    if (context_.state.barometer.temperature_valid) {
        vario.temperature_c =
            wire::divide_rounded<int32_t>(context_.state.barometer.temperature_dc, 10);
        vario.temperature_valid = true;
    }

    if (own.climb_valid) {
        const int32_t climb_mm_s = own.climb_mm_s;
        vario.vario_cm_s = (climb_mm_s >= 0 ? climb_mm_s + 5 : climb_mm_s - 5) / 10;
        vario.vario_valid = true;
    }

    vario.battery_percent = context_.state.power.battery.percent;
    vario.battery_valid = context_.state.power.battery.valid;

    write(sentence_, protocol::format_lk8ex1(sentence_, sizeof(sentence_), vario));
}

void NmeaService::emit_targets(uint32_t now_ms) {
    const comms::ResolvedOwnship resolved =
        context_.state.peer_own.resolve(context_.state.own, now_ms);
    const model::Ownship own = flight::carried_to(resolved.own, now_ms);
    if (!own.fix_valid) return;

    int sent = 0;
    const int from = cursor_;
    for (int step = 0; step < traffic::TrafficTable::kMaxTargets && sent < kTargetsPerPass;
         step++) {
        const int slot = (from + step) % traffic::TrafficTable::kMaxTargets;
        const traffic::Target* target = context_.state.traffic.at(slot);
        if (target == nullptr || !target->used) continue;
        const int length = protocol::format_pflaa(
            sentence_, sizeof(sentence_), own, flight::carried_to(target->observation, now_ms),
            traffic::to_number(target->alarm_level),
            context_.state.callsigns.find(target->observation.address_mapping_table,
                                          target->observation.address));
        if (length <= 0) continue;
        write(sentence_, length);
        resumes_[resume_count_++] = {pass_bytes_, (slot + 1) % traffic::TrafficTable::kMaxTargets};
        sent++;
    }
    emit_non_directional(own);
}

void NmeaService::emit_non_directional(const model::Ownship& own) {
    static_assert(kNonDirectionalPerPass == 1, "a pass ranks one transponder into one row");
    traffic::BearinglessRow nearest{};
    const traffic::BearinglessRanking ranking =
        traffic::rank_bearingless(context_.state.bearingless, context_.state.traffic,
                                  context_.state.callsigns, own, &nearest, kNonDirectionalPerPass);
    if (ranking.shown > 0)
        write(sentence_,
              protocol::format_pflaa_non_directional(sentence_, sizeof(sentence_), nearest.address,
                                                     nearest.up_m, nearest.callsign));
}

void NmeaService::write(const char* sentence, int bytes) {
    if (bytes <= 0 || pass_bytes_ + bytes > kPassBytes) return;
    std::memcpy(pass_ + pass_bytes_, sentence, static_cast<size_t>(bytes));
    pass_bytes_ += bytes;
}

void NmeaService::drain() {
    while (pass_sent_ < pass_bytes_) {
        const int rest = pass_bytes_ - pass_sent_;
        const int take = rest < payload_ ? rest : payload_;
        const Status sent = context_.roles.link.send(
            events::Endpoint::Nmea,
            ConstByteSpan(reinterpret_cast<const uint8_t*>(pass_) + pass_sent_,
                          static_cast<size_t>(take)));
        if (sent == Status::WouldBlock) return;
        if (sent == Status::Unsubscribed) {
            pass_bytes_ = pass_sent_ = 0;
            return;
        }
        if (!is_ok(sent)) {
            abandon_pass();
            return;
        }
        pass_sent_ += take;
        for (int i = 0; i < resume_count_ && resumes_[i].end <= pass_sent_; i++)
            cursor_ = resumes_[i].cursor;
    }
}

void NmeaService::abandon_pass() {
    link_drops_++;
    pass_bytes_ = pass_sent_ = 0;
}

}
