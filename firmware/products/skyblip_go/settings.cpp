#include "products/skyblip_go/settings.h"

#include <cstring>

#include "core/comms/link_registry.h"
#include "core/power/battery.h"
#include "core/protocol/callsign.h"
#include "core/settings/address.h"
#include "core/util/cbor.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/aircraft_set.h"

namespace skyblip::go {

namespace {

bool callsign_is_typeable(const char* callsign) {
    size_t at = 0;
    for (; at < kCallsignBytes && callsign[at] != 0; at++)
        if (!protocol::is_callsign_character(callsign[at])) return false;
    if (at == kCallsignBytes) return false;
    for (; at < kCallsignBytes; at++)
        if (callsign[at] != 0) return false;
    return true;
}

bool use_order_valid(const Settings& settings) {
    bool seen[kAircraftCeiling] = {};
    for (int i = 0; i < kAircraftCeiling; i++) {
        const uint8_t index = settings.use_order[i];
        if (i >= settings.aircraft_count) {
            if (index != 0) return false;
            continue;
        }
        if (index >= settings.aircraft_count || seen[index]) return false;
        seen[index] = true;
    }
    return true;
}

template <class Value, class Assign>
Status apply_key(const Result<Value>& read, Assign assign) {
    if (read.status() == Status::NotFound) return Status::Ok;
    if (!read.ok()) return read.status();
    return assign(read.value());
}

Status apply_device_settings(Settings& next, const cbor::Reader& frame) {
    Status status = apply_key(frame.read_unsigned(link::set_key::kAlarm), [&](uint32_t value) {
        if (value > static_cast<uint32_t>(Alarm::Loud)) return Status::OutOfRange;
        next.alarm = static_cast<Alarm>(value);
        return Status::Ok;
    });
    if (status == Status::Ok)
        status = apply_key(frame.read_unsigned(link::set_key::kPanelDrive), [&](uint32_t value) {
            if (value > static_cast<uint32_t>(ports::PanelDrive::Held)) return Status::OutOfRange;
            next.panel_drive = static_cast<ports::PanelDrive>(value);
            return Status::Ok;
        });
    if (status == Status::Ok)
        status = apply_key(frame.read_unsigned(link::set_key::kPowerSwitch), [&](uint32_t value) {
            if (value > static_cast<uint32_t>(power::Switch::Cable)) return Status::OutOfRange;
            next.power_switch = static_cast<power::Switch>(value);
            return Status::Ok;
        });
    if (status == Status::Ok)
        status = apply_key(frame.read_unsigned(link::set_key::kUnits), [&](uint32_t value) {
            if (value > static_cast<uint32_t>(Units::Metric)) return Status::OutOfRange;
            next.units = static_cast<Units>(value);
            return Status::Ok;
        });
    if (status == Status::Ok)
        status = apply_key(frame.read_unsigned(link::set_key::kPlot), [&](uint32_t value) {
            if (value > static_cast<uint32_t>(RadarPlot::ToScale)) return Status::OutOfRange;
            next.plot = static_cast<RadarPlot>(value);
            return Status::Ok;
        });
    if (status == Status::Ok)
        status = apply_key(frame.read_boolean(link::set_key::kModeS), [&](bool value) {
            next.mode_s = value;
            return Status::Ok;
        });
    if (status == Status::Ok)
        status = apply_key(frame.read_integer(link::set_key::kBatteryOffsetMv), [&](int32_t value) {
            if (value < -power::kCalibrationCeilingMv || value > power::kCalibrationCeilingMv)
                return Status::OutOfRange;
            next.battery_offset_mv = static_cast<int16_t>(value);
            next.battery_offset_manual = true;
            return Status::Ok;
        });
    if (status == Status::Ok)
        status =
            apply_key(frame.read_integer(link::set_key::kFrequencyTrimE1Ppm), [&](int32_t value) {
                if (value < -kFrequencyTrimCeilingE1Ppm || value > kFrequencyTrimCeilingE1Ppm)
                    return Status::OutOfRange;
                next.frequency_trim_e1_ppm = static_cast<int16_t>(value);
                return Status::Ok;
            });
    return status;
}

}

Settings defaults() { return Settings{}; }

Status validate(const Aircraft& aircraft) {
    if (aircraft.aircraft_type > 17) return Status::OutOfRange;
    if (!callsign_is_typeable(aircraft.callsign)) return Status::Invalid;
    if (aircraft.reserved != 0) return Status::Invalid;
    if (aircraft.aircraft_address != kAircraftAddressUnset &&
        !settings::icao_assignable(aircraft.aircraft_address))
        return Status::OutOfRange;
    if (aircraft.flarm_id > settings::kAddressMask) return Status::OutOfRange;
    return Status::Ok;
}

Status validate(const Settings& settings) {
    if (settings.version != Settings::kCurrentVersion) return Status::Unsupported;
    if (settings.alarm > Alarm::Loud) return Status::OutOfRange;
    if (settings.range_step >= kRangeStepCount) return Status::OutOfRange;
    if (settings.plot != RadarPlot::All && settings.plot != RadarPlot::ToScale)
        return Status::OutOfRange;
    if (settings.battery_offset_mv > power::kCalibrationCeilingMv ||
        settings.battery_offset_mv < -power::kCalibrationCeilingMv)
        return Status::OutOfRange;
    if (settings.frequency_trim_e1_ppm > kFrequencyTrimCeilingE1Ppm ||
        settings.frequency_trim_e1_ppm < -kFrequencyTrimCeilingE1Ppm)
        return Status::OutOfRange;
    if (settings.bravo.type > kBluetoothAddressTypeCeiling) return Status::OutOfRange;
    if (settings.power_switch > power::Switch::Cable) return Status::OutOfRange;
    if (settings.panel_drive > ports::PanelDrive::Held) return Status::OutOfRange;
    if (settings.aircraft_count < 1 || settings.aircraft_count > kAircraftCeiling)
        return Status::OutOfRange;
    if (!use_order_valid(settings)) return Status::Invalid;
    for (const uint8_t byte : settings.reserved)
        if (byte != 0) return Status::Invalid;
    for (int i = 0; i < settings.aircraft_count; i++) {
        const Status aircraft = validate(settings.aircraft[i]);
        if (aircraft != Status::Ok) return aircraft;
        if (address_taken(settings, settings.aircraft[i].aircraft_address, i))
            return Status::Duplicate;
    }
    for (int i = settings.aircraft_count; i < kAircraftCeiling; i++)
        if (!(settings.aircraft[i] == Aircraft{})) return Status::Invalid;
    return Status::Ok;
}

void write_config_fields(cbor::Writer& writer, const Settings& settings,
                         settings::AirAddress address) {
    const Aircraft& flown = settings.flown();
    writer.add_unsigned(link::config_key::kVersion, settings.version);
    if (address) writer.add_unsigned(link::config_key::kAddress, *address);
    writer.add_unsigned(link::config_key::kAddressMappingTable,
                        settings::kSkyblipAddressMappingTable);
    writer.add_unsigned(link::config_key::kAircraftType, flown.aircraft_type);
    writer.add_code(link::config_key::kUnits, settings.units);
    writer.add_text(link::config_key::kCallsign, flown.callsign);
    writer.add_unsigned(link::config_key::kAircraftAddress, flown.aircraft_address);
    writer.add_code(link::config_key::kAlarm, settings.alarm);
}

void write_settings_fields(cbor::Writer& writer, const Settings& settings) {
    writer.add_code(link::config_key::kUnits, settings.units);
    writer.add_code(link::config_key::kAlarm, settings.alarm);
}

Status apply_settings(Settings& settings, const cbor::Reader& frame, const Heard& heard) {
    const SetKind kind = set_kind(frame);
    if (kind == SetKind::Mixed) return Status::Invalid;
    Settings next = settings;
    Status status = Status::Ok;
    if (kind != SetKind::Aircraft) status = apply_device_settings(next, frame);
    if (status == Status::Ok && kind != SetKind::Settings)
        status = apply_aircraft_set(next, frame, heard);
    if (status == Status::Ok) status = validate(next);
    if (status != Status::Ok) return status;
    settings = next;
    return Status::Ok;
}

bool contradicts(uint32_t aircraft_address, std::optional<uint32_t> own_transponder) {
    return aircraft_address != kAircraftAddressUnset && own_transponder &&
           aircraft_address != *own_transponder;
}

bool contradicts_flarm(uint32_t flarm_id, std::optional<uint32_t> own_flarm) {
    return flarm_id != kFlarmIdUnset && own_flarm && flarm_id != *own_flarm;
}

}
