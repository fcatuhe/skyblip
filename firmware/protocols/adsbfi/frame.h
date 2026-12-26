#ifndef SKYBLIP_PROTOCOLS_ADSBFI_FRAME_H
#define SKYBLIP_PROTOCOLS_ADSBFI_FRAME_H

#include <cstddef>
#include <cstdint>

#include "protocols/common/status.h"

namespace skyblip::adsbfi {

struct Record {
    static constexpr size_t kCallsignBytes = 8;

    uint32_t address{0};
    bool non_icao{false};
    bool on_ground{false};
    uint8_t emitter_type_code{0};
    uint8_t emitter_category{0};
    char callsign[kCallsignBytes + 1]{};
    bool position_valid{false};
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    bool seen_pos_valid{false};
    int32_t seen_pos_ds{0};
    bool alt_baro_valid{false};
    int32_t alt_baro_ft{0};
    bool alt_geom_valid{false};
    int32_t alt_geom_ft{0};
    bool speed_valid{false};
    int32_t speed_dkt{0};
    bool track_valid{false};
    int32_t track_ddeg{0};
    bool climb_valid{false};
    bool climb_geometric{false};
    int32_t climb_fpm{0};
};

wire::Status parse_response(const char* json, size_t length, uint32_t& now_utc_s, int32_t& now_ms,
                            Record* out, int capacity, int& count);

}

#endif
