#include <cstring>

#include "products/skyblip_go/services/bravo.h"

namespace skyblip::go {

namespace {
uint32_t seconds_later_ms(uint32_t edge_ms, uint32_t at_s, uint32_t edge_s) {
    const int64_t later_ms = static_cast<int64_t>(static_cast<int32_t>(at_s - edge_s)) * 1000;
    return edge_ms + static_cast<uint32_t>(later_ms);
}
}  // namespace

// INFO: fc 12nov26 forwarding is never evidence: nothing here reads when the frame arrived
void BravoService::fold(const comms::PeerObservation& peer, uint32_t now_ms) {
    if (!paired(settings_) || link_ != BravoLink::Up) return;
    const std::optional<uint32_t> edge_ms = second_edge_ms(peer.at.at_s, now_ms);
    if (!edge_ms) {
        unplaced_++;
        log(BravoVerdict::Unplaced, &peer, now_ms);
        return;
    }
    model::AircraftObservation observation = peer.observation;
    observation.received = peer.at;
    // INFO: fc 12nov26 an instant known to the second only is its start, so a target only ever ages
    observation.at_ms = *edge_ms + (peer.at.phase_valid ? peer.at.into_ms : 0u);
    if (static_cast<int32_t>(observation.at_ms - now_ms) > static_cast<int32_t>(kAheadCeilingMs)) {
        unplaced_++;
        log(BravoVerdict::Unplaced, &peer, now_ms);
        return;
    }

    adsb_capture_.record(observation, now_ms);
    if (peer.callsign[0] != 0)
        context_.state.callsigns.learn(observation.address_mapping_table, observation.address,
                                       peer.callsign,
                                       peer.callsign_dated ? peer.callsign_heard_s : peer.at.at_s);
    context_.state.traffic.update(observation, context_.state.traffic_now_s(now_ms));
    folded_++;
    log(BravoVerdict::Folded, &peer, now_ms);
}

// INFO: fc 15nov26 stamped when it reached the Go, as the radio log stamps a reception
void BravoService::log(BravoVerdict verdict, const comms::PeerObservation* peer, uint32_t now_ms) {
    BravoLogEntry entry{};
    entry.verdict = verdict;
    entry.at = context_.instant(now_ms);
    if (peer != nullptr) {
        entry.address = peer->observation.address;
        entry.address_valid = true;
        entry.pressure_altitude_ft = peer->observation.pressure_altitude_ft;
        entry.pressure_altitude_valid = peer->observation.pressure_altitude_valid;
        std::memcpy(entry.callsign, peer->callsign, sizeof(entry.callsign));
    }
    log_.record(entry);
}

bool BravoService::times_bravo_traffic() const {
    const timing::ClockState& clock = context_.state.clock;
    return (clock.pps_locked && clock.utc_s != 0) || context_.state.own.utc_valid;
}

// INFO: fc 12nov26 the PPS edge a UTC second was anchored to, else the fix that named it
// | 27nov26 or the second a silent receiver last named, as traffic_now_s counts it
std::optional<uint32_t> BravoService::second_edge_ms(uint32_t at_s, uint32_t now_ms) const {
    const timing::ClockState& clock = context_.state.clock;
    const model::Ownship& own = context_.state.own;
    if (!times_bravo_traffic()) return std::nullopt;
    if (clock.pps_locked && clock.utc_s != 0)
        return seconds_later_ms(static_cast<uint32_t>(clock.utc_edge_us / 1000), at_s, clock.utc_s);
    const std::optional<timing::UtcReference> reference = timing::utc_reference(clock, now_ms);
    if (reference) return seconds_later_ms(reference->opened_ms, at_s, reference->utc_s);
    return seconds_later_ms(own.fix_at_ms - own.utc_ms, at_s, own.utc_s);
}

}  // namespace skyblip::go
