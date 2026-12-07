#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_AIRCRAFT_LIST_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_AIRCRAFT_LIST_H

#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

constexpr int kAircraftNameCells = 12;
constexpr size_t kAircraftNameBytes = kAircraftNameCells + 1;
constexpr const char* kNewAircraftName = "NEW";
constexpr const char* kNoAircraftName = "NO AIRCRAFT";

bool aircraft_identified(const Aircraft& aircraft);

int aircraft_name(char* out, const Aircraft& aircraft, int cells = kAircraftNameCells);

uint32_t aircraft_revision(const Settings& settings);

inline bool aircraft_full(const Settings& settings) {
    return settings.aircraft_count >= kAircraftCeiling;
}

int aircraft_with_address(const Settings& settings, uint32_t aircraft_address);
int aircraft_with_flarm(const Settings& settings, uint32_t flarm_id);
int aircraft_count_with_flarm(const Settings& settings, uint32_t flarm_id);

bool address_taken(const Settings& settings, uint32_t aircraft_address, int index);

int used_longest_ago(const Settings& settings);
int used_before(const Settings& settings, int index);

void use_aircraft(Settings& settings, int index);
Status add_aircraft(Settings& settings, const Aircraft& aircraft, bool use);
Status replace_aircraft(Settings& settings, const Aircraft& aircraft);
Status delete_aircraft(Settings& settings, int index);

}

#endif
