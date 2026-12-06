#include "products/skyblip_go/aircraft_set.h"

#include <cstring>

#include "core/comms/link_registry.h"
#include "core/settings/address.h"
#include "products/skyblip_go/aircraft_list.h"

namespace skyblip::go {

namespace {

namespace key = link::set_key;

bool device_key(uint32_t number) {
    switch (number) {
        case key::kUnits:
        case key::kAlarm:
        case key::kPanelDrive:
        case key::kPowerSwitch:
        case key::kPlot:
        case key::kModeS:
        case key::kBatteryOffsetMv:
        case key::kFrequencyTrimE1Ppm: return true;
        default: return false;
    }
}

bool aircraft_field_key(uint32_t number) {
    return number == key::kAircraftType || number == key::kCallsign ||
           number == key::kAircraftAddress || number == key::kFlarmId;
}

bool operation_key(uint32_t number) {
    return number == key::kAircraftRevision || number == key::kEditAircraft ||
           number == key::kAddAircraft || number == key::kUseAircraft ||
           number == key::kDeleteAircraft;
}

Result<std::optional<uint32_t>> optional_unsigned(const cbor::Reader& frame, uint32_t number) {
    const Result<uint32_t> read = frame.read_unsigned(number);
    if (read.status() == Status::NotFound) return std::optional<uint32_t>{};
    if (!read.ok()) return read.status();
    return std::optional<uint32_t>{read.value()};
}

struct Fields {
    bool any{false};
    bool address{false};
    bool flarm{false};
};

Status apply_fields(const cbor::Reader& frame, Aircraft& aircraft, Fields& fields) {
    const Result<uint32_t> type = frame.read_unsigned(key::kAircraftType);
    if (type.ok()) {
        if (type.value() > UINT8_MAX) return Status::OutOfRange;
        aircraft.aircraft_type = static_cast<uint8_t>(type.value());
        fields.any = true;
    } else if (type.status() != Status::NotFound) {
        return type.status();
    }
    const Result<uint32_t> address = frame.read_unsigned(key::kAircraftAddress);
    if (address.ok()) {
        if (address.value() != kAircraftAddressUnset && !settings::icao_assignable(address.value()))
            return Status::OutOfRange;
        aircraft.aircraft_address = address.value();
        fields.any = fields.address = true;
    } else if (address.status() != Status::NotFound) {
        return address.status();
    }
    const Result<uint32_t> flarm = frame.read_unsigned(key::kFlarmId);
    if (flarm.ok()) {
        if (flarm.value() > settings::kAddressMask) return Status::OutOfRange;
        aircraft.flarm_id = flarm.value();
        fields.any = fields.flarm = true;
    } else if (flarm.status() != Status::NotFound) {
        return flarm.status();
    }
    char callsign[kCallsignBytes] = {0};
    const Status read = frame.read_text(key::kCallsign, callsign, sizeof(callsign));
    if (read == Status::Ok) {
        std::memcpy(aircraft.callsign, callsign, kCallsignBytes);
        fields.any = true;
    } else if (read != Status::NotFound) {
        return read;
    }
    return Status::Ok;
}

Status check_heard(const Aircraft& aircraft, const Fields& fields, const Heard& heard) {
    if (fields.address && contradicts(aircraft.aircraft_address, heard.own_transponder))
        return Status::Conflict;
    if (fields.flarm && contradicts_flarm(aircraft.flarm_id, heard.own_flarm))
        return Status::Mismatch;
    return Status::Ok;
}

Status edit(Settings& settings, int index, const cbor::Reader& frame, const Heard& heard) {
    if (index < 0 || index >= settings.aircraft_count) return Status::OutOfRange;
    Aircraft& aircraft = settings.aircraft[index];
    Fields fields;
    const Status applied = apply_fields(frame, aircraft, fields);
    if (applied != Status::Ok) return applied;
    if (index == settings.in_use()) {
        const Status checked = check_heard(aircraft, fields, heard);
        if (checked != Status::Ok) return checked;
    }
    if (fields.address && address_taken(settings, aircraft.aircraft_address, index))
        return Status::Duplicate;
    return Status::Ok;
}

Status add(Settings& settings, bool use, const cbor::Reader& frame, const Heard& heard) {
    Aircraft aircraft{};
    Fields fields;
    const Status applied = apply_fields(frame, aircraft, fields);
    if (applied != Status::Ok) return applied;
    if (use) {
        const Status checked = check_heard(aircraft, fields, heard);
        if (checked != Status::Ok) return checked;
    }
    return add_aircraft(settings, aircraft, use);
}

bool has_fields(const cbor::Reader& frame) {
    cbor::Entry entry;
    for (int i = 0; frame.entry(i, entry); i++)
        if (aircraft_field_key(entry.key)) return true;
    return false;
}

}

SetKind set_kind(const cbor::Reader& frame) {
    bool device = false, fields = false, operation = false;
    cbor::Entry entry;
    for (int i = 0; frame.entry(i, entry); i++) {
        device = device || device_key(entry.key);
        fields = fields || aircraft_field_key(entry.key);
        operation = operation || operation_key(entry.key);
    }
    if (operation) return device ? SetKind::Mixed : SetKind::Aircraft;
    return fields ? SetKind::Legacy : SetKind::Settings;
}

Status read_aircraft_set(const cbor::Reader& frame, AircraftSet& out) {
    const auto revision = optional_unsigned(frame, key::kAircraftRevision);
    const auto edited = optional_unsigned(frame, key::kEditAircraft);
    const auto used = optional_unsigned(frame, key::kUseAircraft);
    const auto deleted = optional_unsigned(frame, key::kDeleteAircraft);
    const Result<bool> added = frame.read_boolean(key::kAddAircraft);
    if (!revision.ok() || !edited.ok() || !used.ok() || !deleted.ok()) return Status::Invalid;
    if (!added.ok() && added.status() != Status::NotFound) return Status::Invalid;
    const bool adds = added.ok() && added.value();
    const int operations = (edited.value() ? 1 : 0) + (adds ? 1 : 0) +
                           (used.value() && !adds ? 1 : 0) + (deleted.value() ? 1 : 0);
    if (operations > 1) return Status::Invalid;
    if (operations == 1 && !revision.value()) return Status::Invalid;
    const bool fields = has_fields(frame);
    AircraftSet set;
    set.revision = revision.value();
    if (adds) {
        set.operation = used.value() ? AircraftOperation::AddAndUse : AircraftOperation::Add;
        set.index = static_cast<int>(used.value().value_or(0) & 0xFF);
        if (used.value() && *used.value() > static_cast<uint32_t>(kAircraftCeiling))
            return Status::OutOfRange;
    } else if (used.value() || deleted.value()) {
        if (fields) return Status::Invalid;
        const uint32_t index = used.value() ? *used.value() : *deleted.value();
        if (index >= static_cast<uint32_t>(kAircraftCeiling)) return Status::OutOfRange;
        set.operation = used.value() ? AircraftOperation::Use : AircraftOperation::Delete;
        set.index = static_cast<int>(index);
    } else if (edited.value()) {
        if (*edited.value() >= static_cast<uint32_t>(kAircraftCeiling)) return Status::OutOfRange;
        set.operation = AircraftOperation::Edit;
        set.index = static_cast<int>(*edited.value());
    }
    out = set;
    return Status::Ok;
}

Status apply_aircraft_set(Settings& settings, const cbor::Reader& frame, const Heard& heard) {
    AircraftSet set;
    const Status read = read_aircraft_set(frame, set);
    if (read != Status::Ok) return read;
    if (set.revision && *set.revision != aircraft_revision(settings)) return Status::Stale;
    switch (set.operation) {
        case AircraftOperation::EditInUse: return edit(settings, settings.in_use(), frame, heard);
        case AircraftOperation::Edit: return edit(settings, set.index, frame, heard);
        case AircraftOperation::Add: return add(settings, false, frame, heard);
        case AircraftOperation::AddAndUse:
            if (set.index != settings.aircraft_count) return Status::Invalid;
            return add(settings, true, frame, heard);
        case AircraftOperation::Use:
            if (set.index >= settings.aircraft_count) return Status::OutOfRange;
            use_aircraft(settings, set.index);
            return Status::Ok;
        case AircraftOperation::Delete: return delete_aircraft(settings, set.index);
    }
    return Status::Invalid;
}

std::optional<AircraftChange> aircraft_change(const Settings& from, const cbor::Reader& frame) {
    if (set_kind(frame) != SetKind::Aircraft) return std::nullopt;
    AircraftSet set;
    if (read_aircraft_set(frame, set) != Status::Ok) return std::nullopt;
    Settings to = from;
    if (apply_aircraft_set(to, frame, Heard{}) != Status::Ok) return std::nullopt;
    AircraftChange change;
    change.operation = set.operation;
    switch (set.operation) {
        case AircraftOperation::EditInUse: change.aircraft = to.flown(); break;
        case AircraftOperation::Edit: change.aircraft = to.aircraft[set.index]; break;
        case AircraftOperation::Add:
        case AircraftOperation::AddAndUse:
            change.aircraft = to.aircraft[to.aircraft_count - 1];
            break;
        case AircraftOperation::Use: change.aircraft = to.flown(); break;
        case AircraftOperation::Delete:
            change.aircraft = from.aircraft[set.index];
            if (set.index == from.in_use()) change.next_in_use = to.flown();
            break;
    }
    return change;
}

}
