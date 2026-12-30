#include "products/skypost/services/uplink.h"

#include <algorithm>
#include <cstring>

#include "core/settings/address.h"
#include "protocols/adsl/media_access.h"
#include "protocols/adsl/uplink.h"

namespace skyblip::skypost {

namespace {

constexpr uint32_t kFullAirMs = (adsl::kUplinkBurstUs + 999) / 1000;
constexpr uint32_t kBackoffUnitUs = 1000;
constexpr uint32_t kBackoffUnits = adsl::kOBandBackoff.ceiling_us / kBackoffUnitUs;

uint32_t air_us_of(size_t frame_bytes) {
    const uint32_t bits = adsl::kUplinkPreambleChips + adsl::kUplinkSyncBits +
                          8u * static_cast<uint32_t>(frame_bytes);
    return bits * 1000000u / adsl::kUplinkChipRateBps;
}

uint64_t instant_us(uint64_t edge_us, int phase_ms) {
    return edge_us + static_cast<uint64_t>(phase_ms) * 1000;
}

}

void UplinkService::configure(const Settings& settings) {
    state_.mode = settings.relay_mode;
    state_.conducted_dbm = uplink::conducted_power_dbm(
        settings.antenna_gain_centi_dbd, settings.cable_loss_centi_db, radio_ceiling_dbm_);
    state_.erp_centi_dbm = int32_t{state_.conducted_dbm} * 100 + settings.antenna_gain_centi_dbd -
                           settings.cable_loss_centi_db;
}

void UplinkService::set_activation(settings::AirAddress address) {
    activated_ = address.has_value();
    station_address_ = address.value_or(0);
}

void UplinkService::begin(uint32_t now_ms) {
    begun_ms_ = now_ms;
    state_.radio_healthy = is_ok(rf_.begin());
}

void UplinkService::halt() {
    pending_ = false;
    state_.radio_healthy = false;
    rf_.abort();
    rf_.sleep();
}

void UplinkService::tick(uint32_t now_ms, uint64_t now_us, const GnssService& gnss,
                         bool list_fresh) {
    if (!state_.radio_healthy && now_ms - begun_ms_ >= kRadioRetryPeriodMs) begin(now_ms);
    if (const std::optional<UtcInstant> utc = gnss.utc_at(now_us))
        table_.drop_aged(utc->utc_s, utc->into_ms);
    publish(now_ms);

    const bool open = gate_open(gnss, list_fresh, now_ms);
    if (pending_) {
        const Burst& flying = bursts_[flying_];
        if (!open && is_ok(rf_.withdraw(flying.tx_at_us))) {
            pending_ = false;
        } else if (now_us > flying.tx_at_us + flying.air_us + kReportCeilingUs) {
            state_.missed++;
            spend(now_ms);
            settle(now_us);
        }
        return;
    }
    if (!open) return;

    const uint64_t edge_us = gnss.clock().pps_edge_us;
    if (second_.edge_us != edge_us) open_second(edge_us);
    if (second_.packets >= kMaxPacketsPerSecond) return;
    const uint64_t tx_at_us = std::max(second_.next_us, now_us + kArmFloorUs);
    if (tx_at_us > now_us + kArmCeilingUs || tx_at_us > last_tx_us(adsl::kUplinkBurstUs)) return;
    const timing::SlotPlan slot =
        timing::Scheduler::ground_plan(static_cast<int>((tx_at_us - edge_us) / 1000), gnss.clock());
    if (!slot.tx_allowed || slot.frequency_hz != adsl::kOBandHz) return;

    Burst& burst = bursts_[1 - flying_];
    burst.tx_at_us = tx_at_us;
    burst.first_try_us = tx_at_us;
    if (!compose(burst, gnss, now_ms) || !is_ok(arm(burst))) return;
    flying_ = 1 - flying_;
    pending_ = true;
    second_.packets++;
}

bool UplinkService::gate_open(const GnssService& gnss, bool list_fresh, uint32_t now_ms) const {
    return state_.radio_healthy && activated_ && gnss.state().pps_locked && gnss.state().position &&
           list_fresh && air_time_.may_spend(now_ms, kFullAirMs);
}

void UplinkService::open_second(uint64_t edge_us) {
    second_ = Second{};
    second_.edge_us = edge_us;
    second_.next_us = instant_us(edge_us, timing::kGroundEmitStartMs) + draw(kFirstJitterUs);
}

bool UplinkService::compose(Burst& burst, const GnssService& gnss, uint32_t now_ms) {
    const std::optional<UtcInstant> sent_at = gnss.utc_at(burst.tx_at_us);
    const std::optional<uplink::StationPosition>& position = gnss.state().position;
    if (!sent_at || !position) return false;
    const bool callsign_turn =
        second_.packets == kMaxPacketsPerSecond - 1 &&
        (!callsign_burst_ms_ || now_ms - *callsign_burst_ms_ >= kCallsignBurstPeriodMs);
    if (callsign_turn && compose_callsigns(burst, *sent_at, *position, now_ms)) return true;
    return compose_traffic(burst, *sent_at, *position) ||
           compose_callsigns(burst, *sent_at, *position, now_ms);
}

bool UplinkService::compose_traffic(Burst& burst, const UtcInstant& sent_at,
                                    const uplink::StationPosition& position) {
    std::array<model::AircraftObservation, uplink::RelayTable::kBatchTargets> targets{};
    burst.aircraft = table_.select_batch(sent_at.utc_s, sent_at.into_ms, position, targets.data(),
                                         static_cast<int>(targets.size()));
    if (burst.aircraft == 0) return false;
    uint8_t packet[uplink::RelayTable::kPacketBytes];
    if (!is_ok(table_.encode_batch(targets.data(), burst.aircraft, sent_at.utc_s, sent_at.into_ms,
                                   station_address_, packet)))
        return false;
    const size_t bytes = adsl::encode_o_band(packet, burst.chips.data());
    burst.bytes = static_cast<uint8_t>(bytes - sizeof(adsl::kUplinkSync));
    burst.air_us = air_us_of(burst.bytes);
    burst.has_ages = true;
    for (size_t i = 0; i < static_cast<size_t>(burst.aircraft); i++)
        burst.age_ms[i] = targets[i].fix_age_ms;
    return true;
}

bool UplinkService::compose_callsigns(Burst& burst, const UtcInstant& sent_at,
                                      const uplink::StationPosition& position, uint32_t now_ms) {
    std::array<adsl_edge::CallsignRecord, uplink::RelayTable::kCallsignBatchTargets> records{};
    const int count = table_.select_callsign_batch(
        sent_at.utc_s, sent_at.into_ms, position, records.data(), static_cast<int>(records.size()));
    if (count == 0) return false;
    uint8_t packet[uplink::RelayTable::kPacketBytes];
    if (!is_ok(table_.encode_callsign_batch(records.data(), count, station_address_, packet)))
        return false;
    const size_t bytes = adsl::encode_o_band(packet, burst.chips.data());
    burst.bytes = static_cast<uint8_t>(bytes - sizeof(adsl::kUplinkSync));
    burst.air_us = air_us_of(burst.bytes);
    burst.aircraft = 0;
    burst.has_ages = false;
    callsign_burst_ms_ = now_ms;
    return true;
}

Status UplinkService::arm(const Burst& burst) {
    ports::RfPlan plan{};
    plan.start_us = burst.tx_at_us - kDwellLeadUs;
    plan.end_us = burst.tx_at_us + burst.air_us + kDwellTailUs;
    plan.mode = ports::RfMode::RxOBand;
    plan.frequency_hz = adsl::kOBandHz;
    plan.sync = adsl::kUplinkSync;
    plan.sync_bits = adsl::kUplinkSyncBits;
    plan.rx_bytes = static_cast<uint8_t>(1 + adsl::kUplinkMaxLength);
    plan.tx_sync = adsl::kUplinkSync;
    plan.tx_sync_bits = adsl::kUplinkSyncBits;
    plan.tx_preamble_chips = adsl::kUplinkPreambleChips;
    plan.bitrate = adsl::kUplinkChipRateBps;
    plan.deviation_hz = adsl::kUplinkDeviationHz;
    plan.bandwidth_hz = adsl::kUplinkChannelBandwidthHz;
    plan.gaussian_bt_e2 = adsl::kUplinkGaussianBtE2;
    plan.tx = burst.chips.data() + sizeof(adsl::kUplinkSync);
    plan.tx_bytes = burst.bytes;
    plan.tx_at_us = burst.tx_at_us;
    plan.tx_last_key_us = std::min(burst.tx_at_us + kKeyLatenessUs, last_tx_us(burst.air_us));
    plan.tx_conducted_dbm = state_.conducted_dbm;
    return rf_.arm(plan);
}

void UplinkService::apply(const events::RfEvent& event, uint32_t now_ms, uint64_t now_us) {
    if (!pending_ || event.tx_at_us != bursts_[flying_].tx_at_us) return;
    switch (event.type) {
        case events::RfEventType::TxDone:
            count_sent(now_ms);
            spend(now_ms);
            settle(event.keyed_at_us + bursts_[flying_].air_us);
            return;
        case events::RfEventType::Busy: defer(event, now_us); return;
        case events::RfEventType::Missed:
            state_.missed++;
            if (event.keyed_at_us != 0) spend(now_ms);
            settle(now_us);
            return;
        default: return;
    }
}

void UplinkService::defer(const events::RfEvent& event, uint64_t now_us) {
    state_.deferrals++;
    Burst& burst = bursts_[flying_];
    adsl::ChannelAttempt attempt{};
    attempt.at_us = event.at_us;
    attempt.first_us = burst.first_try_us;
    attempt.earliest_us = now_us + kArmFloorUs;
    attempt.last_us = last_tx_us(burst.air_us);
    attempt.backoff = adsl::kOBandBackoff;
    const adsl::AccessVerdict verdict =
        adsl::media_access(attempt, {kBackoffUnitUs, kBackoffUnits, draw(kBackoffUnits)});
    pending_ = verdict.access == adsl::Access::Defer;
    if (pending_) {
        burst.tx_at_us = verdict.at_us;
        rf_.abort();
        pending_ = is_ok(arm(burst));
    }
    if (!pending_) second_.next_us = last_tx_us(0) + 1;
}

void UplinkService::settle(uint64_t end_us) {
    pending_ = false;
    second_.next_us = end_us + adsl::kOBandBackoff.floor_us +
                      draw(adsl::kOBandBackoff.ceiling_us - adsl::kOBandBackoff.floor_us);
}

void UplinkService::count_sent(uint32_t now_ms) {
    sent_.add(now_ms);
    state_.packets_sent++;
    sent_ms_ = now_ms;
    const Burst& burst = bursts_[flying_];
    if (!burst.has_ages || burst.aircraft == 0) return;
    for (size_t i = 0; i < static_cast<size_t>(burst.aircraft); i++) {
        ages_ms_[next_age_] = burst.age_ms[i];
        next_age_ = (next_age_ + 1) % kAgeSamples;
        ages_ = std::min(ages_ + 1, kAgeSamples);
    }
    std::array<int32_t, kAgeSamples> sorted = ages_ms_;
    const size_t middle = ages_ / 2;
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(middle),
                     sorted.begin() + static_cast<std::ptrdiff_t>(ages_));
    state_.median_age_ms = sorted[middle];
}

void UplinkService::spend(uint32_t now_ms) {
    air_time_.spend(now_ms, (bursts_[flying_].air_us + 999) / 1000);
}

void UplinkService::publish(uint32_t now_ms) {
    state_.aircraft = table_.size();
    state_.airtime_left = air_time_.may_spend(now_ms, kFullAirMs);
    state_.airtime_permille = air_time_.permille(now_ms);
    state_.packets_per_min = sent_.per_min(now_ms);
    state_.idle_ms = now_ms - sent_ms_;
}

uint64_t UplinkService::last_tx_us(uint32_t air_us) const {
    return instant_us(second_.edge_us, timing::kGroundEmitEndMs) - air_us;
}

uint32_t UplinkService::draw(uint32_t units) {
    std::array<uint8_t, sizeof(uint32_t)> bytes{};
    if (units == 0 || !random_.draw(bytes)) return 0;
    uint32_t value = 0;
    std::memcpy(&value, bytes.data(), sizeof(value));
    return value % units;
}

}
