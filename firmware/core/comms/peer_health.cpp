#include <cstdint>

#include "core/comms/link_registry.h"
#include "core/comms/peer.h"
#include "core/flight/state.h"
#include "core/settings/address.h"
#include "core/util/cbor.h"

namespace skyblip::comms {

namespace {

using namespace detail;

void write_bravo_position(cbor::Writer& writer, const BravoPosition& position) {
    writer.add_integer(link::health_key::kLatitude1e7, position.latitude_1e7);
    writer.add_integer(link::health_key::kLongitude1e7, position.longitude_1e7);
    writer.add_unsigned(link::health_key::kPositionAgeMs, position.age_ms);
    if (position.altitude_m) writer.add_integer(link::health_key::kAltitudeM, *position.altitude_m);
    if (position.speed_q) {
        writer.add_unsigned(link::health_key::kSpeedQ, *position.speed_q);
        writer.add_unsigned(link::health_key::kTrackC9, position.track_c9);
    }
    if (position.utc_s) writer.add_unsigned(link::health_key::kUtcS, *position.utc_s);
    if (position.altitude_msl_m)
        writer.add_integer(link::health_key::kAltitudeMslM, *position.altitude_msl_m);
    if (position.hdop_e2) writer.add_unsigned(link::health_key::kHdopE2, *position.hdop_e2);
    if (position.vdop_e2) writer.add_unsigned(link::health_key::kVdopE2, *position.vdop_e2);
    if (position.flight_state)
        writer.add_unsigned(link::health_key::kFlightState, *position.flight_state);
}

bool read_own_transponder(const cbor::Reader& reader, PeerHealth& health) {
    OwnTransponderHeard heard{};
    bool addressed = false, categorised = false;
    uint32_t category = 0;
    if (!take(reader.read_unsigned(link::health_key::kOwnTransponder), heard.address, addressed) ||
        !take(reader.read_unsigned(link::health_key::kOwnTransponderCategory), category,
              categorised))
        return false;
    const Status text = reader.read_text(link::health_key::kOwnTransponderCallsign, heard.callsign,
                                         kPeerCallsignBytes);
    if (text != Status::Ok && text != Status::NotFound) return false;
    if (!typeable(heard.callsign)) return false;
    const bool named = text == Status::Ok;
    if (!addressed) return !named && !categorised;
    if (heard.address == 0 || heard.address > settings::kAddressMask || category > UINT8_MAX)
        return false;
    heard.aircraft_category = static_cast<uint8_t>(category);
    health.own_transponder = heard;
    return true;
}

bool read_bravo_status(const cbor::Reader& reader, PeerHealth& health) {
    uint32_t percent = 0, level = 0, rate = 0;
    bool rated = false, percented = false;
    if (!take(reader.read_unsigned(link::health_key::kBatteryPercent), percent, percented) ||
        !take(reader.read_boolean(link::health_key::kCharging), health.charging) ||
        !take(reader.read_boolean(link::health_key::kCharged), health.charged) ||
        !take(reader.read_boolean(link::health_key::kPowerOff), health.power_off) ||
        !take(reader.read_unsigned(link::health_key::kPowerLevel), level) ||
        !take(reader.read_unsigned(link::health_key::kFrameRateHz), rate, rated))
        return false;
    if (percent > 100 || level > static_cast<uint32_t>(power::PowerLevel::Low)) return false;
    const Status text =
        reader.read_text(link::health_key::kFirmware, health.firmware, kPeerFirmwareBytes);
    if (text != Status::Ok && text != Status::NotFound) return false;
    if (percented) health.battery_percent = static_cast<uint8_t>(percent);
    health.power_level = static_cast<power::PowerLevel>(level);
    if (rated) health.frame_rate_hz = rate;
    return true;
}

bool read_bravo_gnss(const cbor::Reader& reader, PeerHealth& health) {
    uint32_t stage = 0, satellites = 0;
    bool staged = false, counted = false;
    if (!take(reader.read_unsigned(link::health_key::kGnssStage), stage, staged) ||
        !take(reader.read_unsigned(link::health_key::kSatellites), satellites, counted))
        return false;
    if (staged && stage > static_cast<uint32_t>(gnss::Stage::Fixed)) return false;
    if (counted &&
        (!staged || stage != static_cast<uint32_t>(gnss::Stage::Fixed) || satellites > UINT8_MAX))
        return false;
    if (staged) health.gnss_stage = static_cast<gnss::Stage>(stage);
    if (counted) health.satellites = static_cast<uint8_t>(satellites);
    return true;
}

bool read_utc_source(const cbor::Reader& reader, PeerHealth& health) {
    uint32_t source = 0;
    bool sourced = false;
    if (!take(reader.read_unsigned(link::health_key::kUtcSource), source, sourced)) return false;
    if (!sourced) return true;
    if (!health.utc_valid || source > static_cast<uint32_t>(UtcSource::Go)) return false;
    health.utc_source = static_cast<UtcSource>(source);
    return true;
}

bool read_bravo_position(const cbor::Reader& reader, PeerHealth& health) {
    BravoPosition position{};
    int32_t altitude_m = 0, altitude_msl_m = 0;
    uint32_t age_ms = 0, speed_q = 0, track_c9 = 0, utc_s = 0, hdop_e2 = 0, vdop_e2 = 0,
             flight_state = 0;
    bool latitude = false, longitude = false, aged = false, high = false, fast = false,
         tracked = false, dated = false, msled = false, hdoped = false, vdoped = false,
         flown = false;
    if (!take(reader.read_integer(link::health_key::kLatitude1e7), position.latitude_1e7,
              latitude) ||
        !take(reader.read_integer(link::health_key::kLongitude1e7), position.longitude_1e7,
              longitude) ||
        !take(reader.read_unsigned(link::health_key::kPositionAgeMs), age_ms, aged) ||
        !take(reader.read_integer(link::health_key::kAltitudeM), altitude_m, high) ||
        !take(reader.read_unsigned(link::health_key::kSpeedQ), speed_q, fast) ||
        !take(reader.read_unsigned(link::health_key::kTrackC9), track_c9, tracked) ||
        !take(reader.read_unsigned(link::health_key::kUtcS), utc_s, dated) ||
        !take(reader.read_integer(link::health_key::kAltitudeMslM), altitude_msl_m, msled) ||
        !take(reader.read_unsigned(link::health_key::kHdopE2), hdop_e2, hdoped) ||
        !take(reader.read_unsigned(link::health_key::kVdopE2), vdop_e2, vdoped) ||
        !take(reader.read_unsigned(link::health_key::kFlightState), flight_state, flown))
        return false;
    if (!latitude)
        return !longitude && !aged && !high && !fast && !tracked && !dated && !msled && !hdoped &&
               !vdoped && !flown;
    if (!longitude || !aged || fast != tracked || age_ms > UINT16_MAX ||
        !within(position.latitude_1e7, -kLatitudeCeiling1e7, kLatitudeCeiling1e7) ||
        !within(position.longitude_1e7, -kLongitudeCeiling1e7, kLongitudeCeiling1e7) ||
        (high && (altitude_m < INT16_MIN || altitude_m > INT16_MAX)) ||
        (fast && (speed_q > UINT16_MAX || track_c9 > kTrackCeilingC9)) ||
        (dated && (utc_s == 0 || !health.utc_valid || health.utc_source == UtcSource::Go)) ||
        (msled && (altitude_msl_m < INT16_MIN || altitude_msl_m > INT16_MAX)) ||
        (hdoped && hdop_e2 > UINT16_MAX) || (vdoped && vdop_e2 > UINT16_MAX) ||
        (flown && flight_state > static_cast<uint32_t>(flight::FlightState::Airborne)))
        return false;
    position.age_ms = static_cast<uint16_t>(age_ms);
    if (high) position.altitude_m = static_cast<int16_t>(altitude_m);
    if (fast) position.speed_q = static_cast<uint16_t>(speed_q);
    position.track_c9 = static_cast<uint16_t>(track_c9);
    if (dated) position.utc_s = utc_s;
    if (msled) position.altitude_msl_m = static_cast<int16_t>(altitude_msl_m);
    if (hdoped) position.hdop_e2 = static_cast<uint16_t>(hdop_e2);
    if (vdoped) position.vdop_e2 = static_cast<uint16_t>(vdop_e2);
    if (flown) position.flight_state = static_cast<uint8_t>(flight_state);
    health.position = position;
    return true;
}

}

int write_health(const PeerHealth& health, uint8_t* out, int capacity) {
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, link::Command::Health);
    writer.add_unsigned(link::health_key::kProtocolVersion, kPeerProtocolVersion);
    writer.add_unsigned(link::health_key::kBootEpoch, health.boot_epoch);
    writer.add_boolean(link::health_key::kListening, health.listening);
    writer.add_boolean(link::health_key::kUtcValid, health.utc_valid);
    if (health.last_sequence_valid)
        writer.add_unsigned(link::health_key::kLastSequence, health.last_sequence);
    writer.add_boolean(link::health_key::kAircraftAddressSet, health.aircraft_address_set);
    writer.add_code(link::health_key::kExportReference, health.export_reference);
    writer.add_boolean(link::health_key::kPaired, health.paired);
    if (health.own_transponder) {
        const OwnTransponderHeard& heard = *health.own_transponder;
        writer.add_unsigned(link::health_key::kOwnTransponder, heard.address);
        if (heard.callsign[0] != 0)
            writer.add_text(link::health_key::kOwnTransponderCallsign, heard.callsign);
        if (heard.aircraft_category != 0)
            writer.add_unsigned(link::health_key::kOwnTransponderCategory, heard.aircraft_category);
    }
    if (health.firmware[0] != 0) writer.add_text(link::health_key::kFirmware, health.firmware);
    if (health.battery_percent)
        writer.add_unsigned(link::health_key::kBatteryPercent, *health.battery_percent);
    writer.add_boolean(link::health_key::kCharging, health.charging);
    writer.add_code(link::health_key::kPowerLevel, health.power_level);
    if (health.frame_rate_hz)
        writer.add_unsigned(link::health_key::kFrameRateHz, *health.frame_rate_hz);
    if (health.dismissed_announcement)
        writer.add_unsigned(link::health_key::kDismissedAnnouncement,
                            *health.dismissed_announcement);
    if (health.gnss_stage) writer.add_code(link::health_key::kGnssStage, *health.gnss_stage);
    if (health.satellites) writer.add_unsigned(link::health_key::kSatellites, *health.satellites);
    if (health.utc_valid && health.utc_source)
        writer.add_code(link::health_key::kUtcSource, *health.utc_source);
    if (health.position) write_bravo_position(writer, *health.position);
    if (health.charged) writer.add_boolean(link::health_key::kCharged, true);
    if (health.power_off) writer.add_boolean(link::health_key::kPowerOff, true);
    return writer.finish();
}

Result<PeerHealth> read_health(ConstByteSpan frame) {
    const cbor::Reader reader(frame);
    const Result<uint32_t> code = reader.read_unsigned(link::kCommandKey);
    if (!code.ok() || code.value() != static_cast<uint32_t>(link::Command::Health))
        return Status::Invalid;
    const Result<uint32_t> version = reader.read_unsigned(link::health_key::kProtocolVersion);
    if (!version.ok()) return Status::Invalid;
    if (version.value() != kPeerProtocolVersion) return Status::Unsupported;
    const Result<uint32_t> epoch = reader.read_unsigned(link::health_key::kBootEpoch);
    const Result<bool> listening = reader.read_boolean(link::health_key::kListening);
    const Result<bool> utc_valid = reader.read_boolean(link::health_key::kUtcValid);
    const Result<bool> aircraft_address_set =
        reader.read_boolean(link::health_key::kAircraftAddressSet);
    const Result<bool> paired = reader.read_boolean(link::health_key::kPaired);
    const Result<uint32_t> reference = reader.read_unsigned(link::health_key::kExportReference);
    if (!epoch.ok() || !listening.ok() || !utc_valid.ok() || !aircraft_address_set.ok() ||
        !paired.ok() || !reference.ok() ||
        reference.value() > static_cast<uint32_t>(ExportReference::Own))
        return Status::Invalid;
    PeerHealth health{};
    health.boot_epoch = epoch.value();
    health.listening = listening.value();
    health.utc_valid = utc_valid.value();
    health.aircraft_address_set = aircraft_address_set.value();
    health.paired = paired.value();
    health.export_reference = static_cast<ExportReference>(reference.value());
    if (!read_own_transponder(reader, health) || !read_bravo_status(reader, health) ||
        !read_bravo_gnss(reader, health) || !read_utc_source(reader, health) ||
        !read_bravo_position(reader, health))
        return Status::Invalid;
    uint32_t dismissed = 0;
    bool present = false;
    if (!take(reader.read_unsigned(link::health_key::kDismissedAnnouncement), dismissed, present))
        return Status::Invalid;
    if (present) health.dismissed_announcement = dismissed;
    return health;
}

}
