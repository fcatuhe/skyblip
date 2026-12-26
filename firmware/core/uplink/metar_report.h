#ifndef SKYBLIP_CORE_UPLINK_METAR_REPORT_H
#define SKYBLIP_CORE_UPLINK_METAR_REPORT_H

#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "ports/station_network.h"

namespace skyblip::uplink {

constexpr size_t kMetarPathBytes = 64;
constexpr uint16_t kMetarQnhFloorHpa = 850;
constexpr uint16_t kMetarQnhCeilingHpa = 1100;
constexpr uint16_t kMetarDistanceCeilingKm = 9999;

size_t format_metar_path(char* out, size_t capacity, int32_t latitude_1e7, int32_t longitude_1e7);

Status parse_metar_report(const char* text, size_t bytes, ports::MetarReport& out);

}

#endif
