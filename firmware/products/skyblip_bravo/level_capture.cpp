#include "products/skyblip_bravo/level_capture.h"

#include <algorithm>

#include "core/diagnostics/profile.h"
#include "core/events/stamp.h"
#include "core/flight/extrapolate.h"
#include "core/traffic/range.h"
#include "protocols/adsl/packet.h"

namespace skyblip::bravo {

bool LevelCapture::record(const events::AdsbFrame& frame, const adsb::Message& message,
                          const model::Ownship& own, uint32_t aircraft_address, uint32_t now_ms) {
    const diagnostics::Recorder& recorder = context_.diagnostics;
    if (!frame.rssi_valid || !recorder.armed() ||
        !diagnostics::lists(recorder.profile(), diagnostics::Type::Level))
        return false;
    diagnostics::Level level{};
    level.address = message.address;
    level.downlink_format = message.downlink_format;
    level.rssi_high_raw = frame.rssi_high_raw;
    level.rssi_avg_raw = frame.rssi_avg_raw;
    level.lqi_raw = frame.lqi_raw;
    level.frames_in_read = frame.frames_in_read;
    level.emitter = message.address_qualifier == adsb::AddressQualifier::Icao
                        ? transponders_.emitter(message.address)
                        : 0;
    level.frame_repaired = frame.repaired;
    level.by_parity = message.kind == adsb::Kind::Reply;
    level.own = aircraft_address != 0 &&
                message.address_qualifier == adsb::AddressQualifier::Icao &&
                message.address == aircraft_address;
    place(message, own, static_cast<uint32_t>(frame.at_us / 1000), level);
    lift_from_reply(message, own, level);
    const bus::State& state = context_.state;
    const events::Stamp heard = events::stamp_of(
        frame.at_us, state.clock.pps_edge_us, state.clock.pps_locked, state.traffic_now_s(now_ms));
    return context_.diagnostics.record(
        level, diagnostics::instant_of(heard, state.utc_source(now_ms).has_value()));
}

void LevelCapture::place(const adsb::Message& message, const model::Ownship& own, uint32_t heard_ms,
                         diagnostics::Level& out) const {
    const traffic::TrafficTable& table = context_.state.traffic;
    const uint8_t table_id = message.address_qualifier == adsb::AddressQualifier::NonIcao
                                 ? adsl::kAddressTableRandom
                                 : adsl::kAddressTableIcao;
    const traffic::Target* target = table.at(table.find(table_id, message.address));
    if (target == nullptr || !target->used) return;
    const model::AircraftObservation& observation = target->observation;
    const int32_t age_ms = std::max(static_cast<int32_t>(heard_ms - observation.at_ms),
                                    static_cast<int32_t>(heard_ms - own.fix_at_ms));
    if (observation.source != model::Source::Adsb || !observation.position_valid ||
        age_ms > static_cast<int32_t>(kPositionMaxAgeMs))
        return;
    traffic::RangeRow row{};
    if (!traffic::range_to(own, observation, row)) return;
    out.placed = true;
    out.ground_m = static_cast<uint32_t>(row.ground_m);
    out.position_age_ms = static_cast<uint32_t>(std::max(age_ms, 0));
    lift(own, observation, out);
}

void LevelCapture::lift_from_reply(const adsb::Message& message, const model::Ownship& own,
                                   diagnostics::Level& out) {
    if (out.up_valid || message.kind != adsb::Kind::Reply || !message.reply.pressure_altitude_valid)
        return;
    model::AircraftObservation target{};
    target.pressure_altitude_ft = message.reply.pressure_altitude_ft;
    target.pressure_altitude_valid = true;
    target.altitude_valid = false;
    lift(own, target, out);
}

void LevelCapture::lift(const model::Ownship& own, const model::AircraftObservation& target,
                        diagnostics::Level& out) {
    int32_t up_m = 0;
    if (flight::gnss_relative_altitude_m(own, target, up_m)) {
        out.up_valid = true;
    } else if (flight::pressure_relative_altitude_m(own, target, up_m)) {
        out.up_valid = true;
        out.up_from_pressure = true;
    }
    out.up_m = up_m;
}

}
