#ifndef SKYBLIP_CORE_UPLINK_CALLSIGN_DIRECTORY_H
#define SKYBLIP_CORE_UPLINK_CALLSIGN_DIRECTORY_H

#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "ports/station_network.h"

namespace skyblip::uplink {

constexpr size_t kCallsignQueryMaxIds = 12;
constexpr size_t kCallsignsPathBytes = 160;

size_t format_callsigns_path(char* out, size_t capacity, const uint32_t* packed_ids, size_t count);

Status parse_callsigns_response(const char* text, size_t bytes, ports::CallsignEntry* out,
                                size_t capacity, size_t& out_count);

}

#endif
