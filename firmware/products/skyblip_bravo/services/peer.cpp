#include "products/skyblip_bravo/services/peer.h"

#include <algorithm>

#include "core/dfu/update.h"
#include "core/units/units.h"
#include "protocols/adsl/packet.h"

namespace skyblip::bravo {

namespace {

bool same_pin(const PeerPin& a, const PeerPin& b) {
    return a.pinned == b.pinned && (!a.pinned || address_of(a) == address_of(b));
}

ConstByteSpan span_of(const events::RxFrame& frame) {
    return ConstByteSpan(frame.data.data(), frame.bytes);
}

}

Status PeerService::setup() {
    config_.serve_pairing(common::PairingSide::Bravo);
    const std::optional<uint32_t> epoch = comms::draw_boot_epoch(context_.roles.random);
    if (!epoch) return Status::Down;
    boot_epoch_ = *epoch;
    keep_pin();
    return Status::Ok;
}

void PeerService::tick(uint32_t now_ms) {
    forget_gone();
    if (const std::optional<uint16_t> tag = config_.take_pair_request())
        acceptance_ = Acceptance{*tag, now_ms};
    events::RxFrame frame{};
    while (context_.bus.peer_rx.pop(frame)) take(frame, now_ms);
    pairing_.tick(now_ms);
    accept(now_ms);
    keep_pin();
    config_.set_paired_tag(settings_.peer.pinned ? std::optional<uint16_t>(events::bluetooth_tag(
                                                       address_of(settings_.peer)))
                                                 : std::nullopt);
    expire_call(now_ms);
    context_.state.link.pairing_standing = pairing_.requested();
    context_.state.followed_call =
        following_ ? std::optional<annunciation::FollowedCall>(
                         annunciation::FollowedCall{following_->call, following_->boot_epoch})
                   : std::nullopt;
    if (dismissal() != dismissed_told_) health_owed_ = true;

    const GateChoice choice = gate_.choose(context_.state.own, now_ms);
    const std::optional<comms::UtcSource> source = context_.state.utc_source(now_ms);
    send_health(choice, source, now_ms);
    send_observations(choice, source.has_value(), now_ms);
    send_bearingless(choice, source.has_value(), now_ms);
}

uint32_t PeerService::due_in_ms(uint32_t now_ms) const {
    const bool connected =
        std::any_of(gos_.begin(), gos_.end(), [](const Go& go) { return go.used; });
    if (!connected) return runtime::kServiceRestCeilingMs;
    if (health_owed_) return runtime::kServicePassCeilingMs;
    return std::min(runtime::remaining_ms(now_ms - health_sent_ms_, kHealthPeriodMs),
                    ObservationPacer::kTargetUpdateFloorMs);
}

bool PeerService::answer(uint32_t now_ms) {
    if (!pairing_.answer(now_ms)) return false;
    health_owed_ = true;
    context_.state.link.pairing_standing = false;
    return true;
}

bool PeerService::take_peer_power_off_request() {
    const bool requested = peer_power_off_requested_;
    peer_power_off_requested_ = false;
    return requested;
}

void PeerService::request_power_off() {
    forget_gone();
    if (!pinned_go_connected()) return;
    power_off_owed_ = true;
}

void PeerService::drive_power_off(uint32_t now_ms) {
    if (!power_off_owed_) return;
    forget_gone();
    const GateChoice choice = gate_.choose(context_.state.own, now_ms);
    const std::optional<comms::UtcSource> source = context_.state.utc_source(now_ms);
    comms::PeerHealth health = build_health(choice, source, now_ms);
    bool blocked = false;
    for (const Go& go : gos_) {
        if (!go.used || !pairing_.pinned_to(go.address)) continue;
        health.paired = true;
        health.power_off = true;
        health.dismissed_announcement = dismissed_told_;
        uint8_t frame[comms::kPeerPayloadFloorBytes];
        const int bytes = comms::write_health(health, frame, sizeof(frame));
        const Status sent = context_.roles.link.send_to(
            go.peer, events::Endpoint::Peer, ConstByteSpan(frame, static_cast<size_t>(bytes)));
        if (sent == Status::WouldBlock) blocked = true;
    }
    power_off_owed_ = blocked;
}

void PeerService::accept(uint32_t now_ms) {
    if (!acceptance_) return;
    const bool expired = now_ms - acceptance_->since_ms >= kAcceptanceWindowMs;
    if (expired || (pairing_.requested_by(acceptance_->tag) && answer(now_ms))) acceptance_.reset();
}

void PeerService::forget_gone() {
    for (Go& go : gos_) {
        events::BluetoothAddress live{};
        if (!go.used || context_.roles.link.central_of(go.peer, live)) continue;
        if (pairing_.pinned_to(go.address)) gate_.lose_link();
        if (follows(go.address)) following_.reset();
        if (go.asked) pairing_.withdraw(go.address);
        go = Go{};
        pacer_.forget(static_cast<int>(&go - gos_.data()));
        bearingless_pacer_.forget(static_cast<int>(&go - gos_.data()));
    }
}

void PeerService::take(const events::RxFrame& frame, uint32_t now_ms) {
    const Result<comms::PeerClaim> claim = comms::read_peer_claim(span_of(frame));
    if (!claim.ok()) {
        refused_++;
        return;
    }
    bool new_connection = false;
    Go* go = go_of(frame, new_connection);
    if (go == nullptr) return;
    const PeerPin before = settings_.peer;
    const Heard heard = pairing_.hear(go->address, claim.value().paired, new_connection, now_ms);
    const bool changed = !same_pin(before, settings_.peer);
    if (changed) {
        gate_.unpair();
        config_.note_settings_changed();
    }
    switch (heard) {
        case Heard::Pinned:
        case Heard::Committed:
            go->claimed_pin = true;
            hear_claim(claim.value(), now_ms);
            adopt_aircraft_address(claim.value().aircraft_address);
            follow(go->address, claim.value(), now_ms);
            if (heard == Heard::Pinned && claim.value().power_off) peer_power_off_requested_ = true;
            break;
        case Heard::Unpinned:
            health_owed_ = true;
            ask(*go, now_ms);
            break;
        case Heard::Asking: ask(*go, now_ms); break;
        case Heard::Stranger:
            go->claimed_pin = true;
            health_owed_ = true;
            break;
        case Heard::Awaited: break;
    }
}

void PeerService::hear_claim(const comms::PeerClaim& claim, uint32_t now_ms) {
    diagnostics::Instant at = context_.instant(now_ms);
    at.utc_dated = context_.state.utc_source(now_ms) == comms::UtcSource::Own;
    gate_.hear(claim, at, now_ms);
    if (!claim.utc_valid) return;
    timing::ClockState& clock = context_.state.clock;
    clock.claimed_utc_s = claim.at_s;
    clock.claimed_opened_ms = now_ms - (claim.phase_valid ? claim.into_ms : 0u);
}

void PeerService::ask(Go& go, uint32_t now_ms) {
    if (go.asked || (go.claimed_pin && pinned_go_connected())) return;
    if (pairing_.ask(go.address, now_ms)) go.asked = true;
}

bool PeerService::pinned_go_connected() const {
    return std::any_of(gos_.begin(), gos_.end(),
                       [&](const Go& go) { return go.used && pairing_.pinned_to(go.address); });
}

void PeerService::adopt_aircraft_address(uint32_t aircraft_address) {
    const bool cleared = aircraft_address == kAircraftAddressUnset;
    if (cleared && !settings_.aircraft_address_from_go) return;
    if (aircraft_address == settings_.aircraft_address &&
        settings_.aircraft_address_from_go == !cleared)
        return;
    settings_.aircraft_address = aircraft_address;
    settings_.aircraft_address_from_go = !cleared;
    config_.note_settings_changed();
    health_owed_ = true;
}

void PeerService::follow(const events::BluetoothAddress& go, const comms::PeerClaim& claim,
                         uint32_t now_ms) {
    following_ = Following{go, claim.call, claim.boot_epoch, now_ms};
    const Alarm alarm = static_cast<Alarm>(claim.alarm);
    if (settings_.go_alarm == alarm) return;
    settings_.go_alarm = alarm;
    config_.note_settings_changed();
}

void PeerService::expire_call(uint32_t now_ms) {
    if (following_ &&
        (!pairing_.pinned_to(following_->go) || now_ms - following_->heard_ms >= kCallMaxAgeMs))
        following_.reset();
}

bool PeerService::follows(const events::BluetoothAddress& go) const {
    return following_ && following_->go == go;
}

std::optional<uint32_t> PeerService::dismissal() const {
    return following_ ? alarm_.dismissed_announcement(following_->boot_epoch) : std::nullopt;
}

PeerService::Go* PeerService::go_of(const events::RxFrame& frame, bool& new_connection) {
    const events::Peer peer = events::peer_of(frame);
    for (Go& go : gos_)
        if (go.used && go.peer == peer) return &go;
    events::BluetoothAddress address{};
    if (!context_.roles.link.central_of(peer, address)) return nullptr;
    for (Go& go : gos_) {
        if (go.used) continue;
        go = Go{peer, address, false, true};
        new_connection = true;
        pacer_.forget(static_cast<int>(&go - gos_.data()));
        bearingless_pacer_.forget(static_cast<int>(&go - gos_.data()));
        health_owed_ = true;
        return &go;
    }
    return nullptr;
}

void PeerService::keep_pin() {
    const PeerPin& pin = settings_.peer;
    if (same_pin(pin, kept_)) return;
    const Status reserved = pin.pinned
                                ? context_.roles.link.reserve_peer_connection_for(address_of(pin))
                                : context_.roles.link.reserve_peer_connection(false);
    if (reserved == Status::Full) return;
    kept_ = pin;
}

void PeerService::describe_self(comms::PeerHealth& health, uint32_t now_ms) const {
    ports::ImageVersion running{};
    if (context_.roles.dfu.running_version(running))
        dfu::format_version(running, health.firmware, sizeof(health.firmware));
    const power::BatteryState& battery = context_.state.power.battery;
    if (battery.valid) health.battery_percent = battery.percent;
    health.charging = battery.charging;
    health.charged = battery.charged;
    health.power_level = context_.state.power.level;
    if (health.listening) health.frame_rate_hz = receiver_.statistics().frame_rate_hz;
    health.gnss_stage = context_.state.gnss.stage;
    if (context_.state.gnss.stage == gnss::Stage::Fixed)
        health.satellites = context_.state.own.satellites;
    health.position = position_of(context_.state.own, now_ms);
}

std::optional<comms::BravoPosition> PeerService::position_of(const model::Ownship& own,
                                                             uint32_t now_ms) {
    const uint32_t age_ms = now_ms - own.fix_at_ms;
    if (!own.fix_valid || age_ms > UINT16_MAX) return std::nullopt;
    comms::BravoPosition position{};
    position.latitude_1e7 = own.latitude_1e7;
    position.longitude_1e7 = own.longitude_1e7;
    position.age_ms = static_cast<uint16_t>(age_ms);
    const int32_t altitude_m = to_metres(Millimetres(own.altitude_hae_mm)).value;
    if (own.altitude_hae_valid && altitude_m >= INT16_MIN && altitude_m <= INT16_MAX)
        position.altitude_m = static_cast<int16_t>(altitude_m);
    if (own.speed_valid && own.track_valid) {
        position.speed_q = to_speed_q(MillimetresPerSecond(own.speed_mm_s)).value;
        position.track_c9 = to_cordic9(CentiDegrees(own.track_cdeg)).value;
    }
    return position;
}

comms::PeerHealth PeerService::build_health(const GateChoice& choice,
                                            std::optional<comms::UtcSource> source,
                                            uint32_t now_ms) const {
    comms::PeerHealth health{};
    health.boot_epoch = boot_epoch_;
    health.aircraft_address_set = settings_.aircraft_address != kAircraftAddressUnset;
    health.listening = receiver_.listening();
    health.utc_valid = source.has_value();
    health.utc_source = source;
    health.last_sequence_valid = observed_;
    health.last_sequence = sequence_ - 1;
    health.export_reference = choice.reference;
    health.own_transponder = own_transponder_.heard();
    describe_self(health, now_ms);
    return health;
}

void PeerService::send_health(const GateChoice& choice, std::optional<comms::UtcSource> source,
                              uint32_t now_ms) {
    if (!health_owed_ && now_ms - health_sent_ms_ < kHealthPeriodMs) return;
    comms::PeerHealth health = build_health(choice, source, now_ms);
    dismissed_told_ = dismissal();
    bool blocked = false;
    for (const Go& go : gos_) {
        if (!go.used) continue;
        health.paired = pairing_.holds(go.address);
        health.dismissed_announcement =
            pairing_.pinned_to(go.address) ? dismissed_told_ : std::nullopt;
        uint8_t frame[comms::kPeerPayloadFloorBytes];
        const int bytes = comms::write_health(health, frame, sizeof(frame));
        const Status sent = context_.roles.link.send_to(
            go.peer, events::Endpoint::Peer, ConstByteSpan(frame, static_cast<size_t>(bytes)));
        if (sent == Status::WouldBlock) blocked = true;
    }
    health_owed_ = blocked;
    health_sent_ms_ = now_ms;
}

void PeerService::send_observations(const GateChoice& choice, bool utc_valid, uint32_t now_ms) {
    if (!utc_valid || choice.reference == comms::ExportReference::None) return;
    std::array<bool, ObservationPacer::kRecipients> blocked{};
    for (int step = 0; step < traffic::TrafficTable::kMaxTargets; step++) {
        const int slot = (next_target_ + step) % traffic::TrafficTable::kMaxTargets;
        const traffic::Target& target = *context_.state.traffic.at(slot);
        if (!target.used) continue;
        serve(slot, target, blocked, now_ms);
        const bool anyone = std::any_of(gos_.begin(), gos_.end(), [&](const Go& go) {
            return go.used && !blocked[static_cast<size_t>(&go - gos_.data())];
        });
        if (!anyone) {
            next_target_ = slot;
            return;
        }
    }
}

void PeerService::serve(int slot, const traffic::Target& target,
                        std::array<bool, ObservationPacer::kRecipients>& blocked, uint32_t now_ms) {
    const model::AircraftObservation& observation = target.observation;
    const traffic::CallsignTable& callsigns = context_.state.callsigns;
    const uint32_t heard_s =
        callsigns.heard_s(observation.address_mapping_table, observation.address);
    comms::ObservationFrame header{};
    header.boot_epoch = boot_epoch_;
    header.sequence = sequence_;
    header.callsign = callsigns.find(observation.address_mapping_table, observation.address);
    header.callsign_heard_valid = true;
    header.callsign_heard_s = heard_s;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    int bytes = 0;
    bool delivered = false;
    for (int seat = 0; seat < ObservationPacer::kRecipients; seat++) {
        const Go& go = gos_[static_cast<size_t>(seat)];
        if (!go.used || blocked[static_cast<size_t>(seat)]) continue;
        if (!pacer_.owed(seat, slot, target, heard_s, now_ms)) continue;
        if (bytes == 0) bytes = comms::write_observation(observation, header, frame, sizeof(frame));
        const Status sent =
            deliver(ConstByteSpan(frame, static_cast<size_t>(bytes)), seat, blocked);
        if (sent == Status::WouldBlock) continue;
        if (sent == Status::Ok) delivered = true;
        pacer_.spend(seat, slot, target, heard_s, now_ms);
    }
    if (delivered) {
        sequence_++;
        observed_ = true;
    }
}

Status PeerService::deliver(const ConstByteSpan& frame, int seat,
                            std::array<bool, ObservationPacer::kRecipients>& blocked) {
    const Status sent = context_.roles.link.send_to(gos_[static_cast<size_t>(seat)].peer,
                                                    events::Endpoint::Peer, frame);
    if (sent == Status::WouldBlock)
        blocked[static_cast<size_t>(seat)] = true;
    else if (sent != Status::Ok)
        dropped_++;
    return sent;
}

void PeerService::send_bearingless(const GateChoice& choice, bool utc_valid, uint32_t now_ms) {
    if (!utc_valid || choice.reference == comms::ExportReference::None) return;
    std::array<bool, ObservationPacer::kRecipients> blocked{};
    const uint32_t aircraft_address = gate_.aircraft_address(settings_.aircraft_address);
    for (int step = 0; step < Transponders::kMaxTransponders; step++) {
        const int slot = (next_bearingless_ + step) % Transponders::kMaxTransponders;
        const Transponders::Transponder& transponder = *transponders_.at(slot);
        if (!Transponders::bearingless(transponder, aircraft_address, context_.state.traffic,
                                       now_ms))
            continue;
        serve_bearingless(slot, transponder, blocked, now_ms);
        const bool anyone = std::any_of(gos_.begin(), gos_.end(), [&](const Go& go) {
            return go.used && !blocked[static_cast<size_t>(&go - gos_.data())];
        });
        if (!anyone) {
            next_bearingless_ = slot;
            return;
        }
    }
}

void PeerService::serve_bearingless(int slot, const Transponders::Transponder& transponder,
                                    std::array<bool, ObservationPacer::kRecipients>& blocked,
                                    uint32_t now_ms) {
    model::AircraftObservation observation{};
    observation.address = transponder.address;
    observation.address_mapping_table = adsl::kAddressTableIcao;
    observation.source = model::Source::Adsb;
    observation.pressure_altitude_valid = true;
    observation.pressure_altitude_ft = transponder.pressure_altitude_ft;
    observation.received.at_s =
        Transponders::altitude_at_s(transponder, context_.state.traffic_now_s(now_ms), now_ms);
    const traffic::CallsignTable& callsigns = context_.state.callsigns;
    comms::ObservationFrame header{};
    header.boot_epoch = boot_epoch_;
    header.sequence = sequence_;
    header.callsign = callsigns.find(adsl::kAddressTableIcao, transponder.address);
    header.callsign_heard_valid = true;
    header.callsign_heard_s = callsigns.heard_s(adsl::kAddressTableIcao, transponder.address);
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    int bytes = 0;
    bool delivered = false;
    for (int seat = 0; seat < BearinglessPacer::kRecipients; seat++) {
        const Go& go = gos_[static_cast<size_t>(seat)];
        if (!go.used || blocked[static_cast<size_t>(seat)]) continue;
        if (!bearingless_pacer_.owed(seat, slot, transponder, now_ms)) continue;
        if (bytes == 0) bytes = comms::write_observation(observation, header, frame, sizeof(frame));
        const Status sent =
            deliver(ConstByteSpan(frame, static_cast<size_t>(bytes)), seat, blocked);
        if (sent == Status::WouldBlock) continue;
        if (sent == Status::Ok) delivered = true;
        bearingless_pacer_.spend(seat, slot, transponder, now_ms);
    }
    if (delivered) {
        sequence_++;
        observed_ = true;
    }
}

}
