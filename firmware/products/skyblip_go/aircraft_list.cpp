#include "products/skyblip_go/aircraft_list.h"

#include <cstddef>

#include "core/util/crc32.h"
#include "core/util/format.h"

namespace skyblip::go {

namespace {

constexpr int kHexCells = 6;
constexpr const char* kAddressPrefix = "ADS-B ";
constexpr const char* kFlarmPrefix = "FLARM ";

int hex_name(char* out, const char* prefix, uint32_t value, int cells) {
    int written = cells >= kAircraftNameCells ? format_string(out, prefix) : 0;
    written += format_hex(out + written, value, kHexCells);
    return written;
}

int position_in_use_order(const Settings& settings, int index) {
    for (int at = 0; at < settings.aircraft_count; at++)
        if (settings.use_order[at] == index) return at;
    return -1;
}

void move_to_front(Settings& settings, int position) {
    const uint8_t index = settings.use_order[position];
    for (int at = position; at > 0; at--) settings.use_order[at] = settings.use_order[at - 1];
    settings.use_order[0] = index;
}

}

int aircraft_name(char* out, const Aircraft& aircraft, int cells) {
    int written = 0;
    if (aircraft.callsign[0] != 0) {
        while (written < cells && aircraft.callsign[written] != 0) {
            out[written] = aircraft.callsign[written];
            written++;
        }
    } else if (aircraft.aircraft_address != kAircraftAddressUnset) {
        written = hex_name(out, kAddressPrefix, aircraft.aircraft_address, cells);
    } else if (aircraft.flarm_id != kFlarmIdUnset) {
        written = hex_name(out, kFlarmPrefix, aircraft.flarm_id, cells);
    } else {
        written = format_string(out, kNewAircraftName);
    }
    out[written] = 0;
    return written;
}

bool aircraft_identified(const Aircraft& aircraft) {
    return aircraft.callsign[0] != 0 || aircraft.aircraft_address != kAircraftAddressUnset ||
           aircraft.flarm_id != kFlarmIdUnset;
}

uint32_t aircraft_revision(const Settings& settings) {
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&settings);
    const size_t first = offsetof(Settings, aircraft_count);
    const size_t end = offsetof(Settings, aircraft) + sizeof(Aircraft) * settings.aircraft_count;
    return crc32(bytes + first, end - first);
}

int aircraft_with_address(const Settings& settings, uint32_t aircraft_address) {
    if (aircraft_address == kAircraftAddressUnset) return -1;
    for (int i = 0; i < settings.aircraft_count; i++)
        if (settings.aircraft[i].aircraft_address == aircraft_address) return i;
    return -1;
}

int aircraft_with_flarm(const Settings& settings, uint32_t flarm_id) {
    if (flarm_id == kFlarmIdUnset) return -1;
    for (int i = 0; i < settings.aircraft_count; i++)
        if (settings.aircraft[i].flarm_id == flarm_id) return i;
    return -1;
}

int aircraft_count_with_flarm(const Settings& settings, uint32_t flarm_id) {
    if (flarm_id == kFlarmIdUnset) return 0;
    int count = 0;
    for (int i = 0; i < settings.aircraft_count; i++)
        if (settings.aircraft[i].flarm_id == flarm_id) count++;
    return count;
}

bool address_taken(const Settings& settings, uint32_t aircraft_address, int index) {
    if (aircraft_address == kAircraftAddressUnset) return false;
    for (int i = 0; i < settings.aircraft_count; i++)
        if (i != index && settings.aircraft[i].aircraft_address == aircraft_address) return true;
    return false;
}

int used_longest_ago(const Settings& settings) {
    return settings.use_order[settings.aircraft_count - 1];
}

int used_before(const Settings& settings, int index) {
    const int position = position_in_use_order(settings, index);
    if (position < 0 || position + 1 >= settings.aircraft_count) return -1;
    return settings.use_order[position + 1];
}

void use_aircraft(Settings& settings, int index) {
    const int position = position_in_use_order(settings, index);
    if (position > 0) move_to_front(settings, position);
}

Status add_aircraft(Settings& settings, const Aircraft& aircraft, bool use) {
    if (aircraft_full(settings)) return Status::Full;
    if (address_taken(settings, aircraft.aircraft_address, -1)) return Status::Duplicate;
    const int index = settings.aircraft_count;
    settings.aircraft[index] = aircraft;
    settings.use_order[index] = static_cast<uint8_t>(index);
    settings.aircraft_count++;
    if (use) move_to_front(settings, index);
    return Status::Ok;
}

Status replace_aircraft(Settings& settings, const Aircraft& aircraft) {
    const int index = used_longest_ago(settings);
    if (address_taken(settings, aircraft.aircraft_address, index)) return Status::Duplicate;
    settings.aircraft[index] = aircraft;
    use_aircraft(settings, index);
    return Status::Ok;
}

Status delete_aircraft(Settings& settings, int index) {
    if (index < 0 || index >= settings.aircraft_count || settings.aircraft_count <= 1)
        return Status::OutOfRange;
    const int position = position_in_use_order(settings, index);
    if (position < 0) return Status::Invalid;
    const int last = settings.aircraft_count - 1;
    for (int at = position; at < last; at++) settings.use_order[at] = settings.use_order[at + 1];
    settings.use_order[last] = 0;
    for (int at = 0; at < last; at++)
        if (settings.use_order[at] > index) settings.use_order[at]--;
    for (int i = index; i < last; i++) settings.aircraft[i] = settings.aircraft[i + 1];
    settings.aircraft[last] = Aircraft{};
    settings.aircraft_count--;
    return Status::Ok;
}

}
