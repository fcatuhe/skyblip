#ifndef SKYBLIP_HARDWARE_PARTS_LR2021_BYTES_H
#define SKYBLIP_HARDWARE_PARTS_LR2021_BYTES_H

#include <cstdint>

namespace skyblip::parts::lr2021 {

inline void put_be16(uint8_t* out, uint16_t value) {
    out[0] = static_cast<uint8_t>(value >> 8);
    out[1] = static_cast<uint8_t>(value);
}

inline void put_be32(uint8_t* out, uint32_t value) {
    out[0] = static_cast<uint8_t>(value >> 24);
    out[1] = static_cast<uint8_t>(value >> 16);
    out[2] = static_cast<uint8_t>(value >> 8);
    out[3] = static_cast<uint8_t>(value);
}

inline uint32_t be32(const uint8_t* in) {
    return (static_cast<uint32_t>(in[0]) << 24) | (static_cast<uint32_t>(in[1]) << 16) |
           (static_cast<uint32_t>(in[2]) << 8) | in[3];
}

inline uint16_t be16(const uint8_t* in) { return static_cast<uint16_t>((in[0] << 8) | in[1]); }

}

#endif
