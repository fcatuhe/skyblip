#ifndef SKYBLIP_PROTOCOLS_OGN_APRS_FRAME_H
#define SKYBLIP_PROTOCOLS_OGN_APRS_FRAME_H

#include <cstddef>
#include <cstdint>

#include "protocols/common/status.h"

namespace skyblip::ogn_aprs {

constexpr uint8_t kAddressTypeRandom = 0;
constexpr uint8_t kAddressTypeIcao = 1;
constexpr uint8_t kAddressTypeFlarm = 2;
constexpr uint8_t kAddressTypeOgn = 3;

constexpr int32_t kCdpsPerRot = 300;

struct Frame {
    uint32_t address{0};
    uint8_t address_type{kAddressTypeRandom};
    bool adsl_table_valid{false};
    uint8_t adsl_table{0};
    uint8_t aircraft_type{0};
    bool no_track{false};
    bool stealth{false};
    uint8_t hh{0};
    uint8_t mm{0};
    uint8_t ss{0};
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    bool altitude_valid{false};
    int32_t altitude_ft{0};
    bool track_valid{false};
    uint16_t track_deg{0};
    bool speed_valid{false};
    uint16_t speed_kt{0};
    bool climb_valid{false};
    int32_t climb_fpm{0};
    bool turn_valid{false};
    int32_t turn_cdps{0};
};

wire::Status parse(const char* line, size_t length, Frame& out);

}

#endif
