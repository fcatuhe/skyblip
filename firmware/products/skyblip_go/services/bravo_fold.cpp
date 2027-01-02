#include <cstring>

#include "products/skyblip_go/services/bravo.h"
#include "protocols/adsl/packet.h"

namespace skyblip::go {

namespace {
uint32_t seconds_later_ms(uint32_t edge_ms, uint32_t at_s, uint32_t edge_s) {
    const int64_t later_ms = static_cast<int64_t>(static_cast<int32_t>(at_s - edge_s)) * 1000;
    return edge_ms + static_cast<uint32_t>(later_ms);
}
}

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
    observation.at_ms = *edge_ms + (peer.at.phase_valid ? peer.at.into_ms : 0u);
    if (static_cast<int32_t>(observation.at_ms - now_ms) > static_cast<int32_t>(kAheadCeilingMs)) {
        unplaced_++;
        log(BravoVerdict::Unplaced, &peer, now_ms);
        return;
    }

    if (peer.callsign[0] != 0) {
        const uint32_t heard_s = peer.callsign_dated && peer.callsign_heard_s <= peer.at.at_s
                                     ? peer.callsign_heard_s
                                     : peer.at.at_s;
        context_.state.callsigns.learn(observation.address_mapping_table, observation.address,
                                       peer.callsign, heard_s);
    }
    folded_++;
    const uint32_t utc_s = context_.state.traffic_now_s(now_ms);
    if (!observation.position_valid) {
        if (observation.address_mapping_table == adsl::kAddressTableIcao &&
            observation.pressure_altitude_valid)
            context_.state.bearingless.update(observation.address, observation.pressure_altitude_ft,
                                              peer.at.at_s, utc_s);
        log(BravoVerdict::Bearingless, &peer, now_ms);
        return;
    }
    adsb_capture_.record(observation, now_ms);
    if (traffic::age_s(observation.received.at_s, utc_s) <= traffic::forget_s(observation))
        context_.state.traffic.update(observation, utc_s);
    if (!context_.state.traffic.own_aircraft(observation))
        context_.state.signal_check.hear(context_.state.own, observation, utc_s);
    log(BravoVerdict::Folded, &peer, now_ms);
}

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

bool BravoService::times_bravo_traffic(uint32_t now_ms) const {
    const timing::ClockState& clock = context_.state.clock;
    return (clock.pps_locked && clock.utc_s != 0) || context_.state.own.utc_valid ||
           context_.state.peer_own.utc_reference(now_ms).has_value();
}

std::optional<uint32_t> BravoService::second_edge_ms(uint32_t at_s, uint32_t now_ms) const {
    const timing::ClockState& clock = context_.state.clock;
    const model::Ownship& own = context_.state.own;
    if (clock.pps_locked && clock.utc_s != 0)
        return seconds_later_ms(static_cast<uint32_t>(clock.utc_edge_us / 1000), at_s, clock.utc_s);
    if (own.utc_valid) {
        const std::optional<timing::UtcReference> reference = timing::utc_reference(clock, now_ms);
        if (reference) return seconds_later_ms(reference->opened_ms, at_s, reference->utc_s);
        return seconds_later_ms(own.fix_at_ms - own.utc_ms, at_s, own.utc_s);
    }
    if (const std::optional<timing::UtcReference> peer =
            context_.state.peer_own.utc_reference(now_ms))
        return seconds_later_ms(peer->opened_ms, at_s, peer->utc_s);
    return std::nullopt;
}

}
