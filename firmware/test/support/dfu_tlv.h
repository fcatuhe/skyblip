#ifndef SKYBLIP_TEST_SUPPORT_DFU_TLV_H
#define SKYBLIP_TEST_SUPPORT_DFU_TLV_H

#include <cstdint>
#include <vector>

namespace skyblip {

inline void append_uint16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

inline void put_tlv(std::vector<uint8_t>& out, uint16_t type, const uint8_t* value,
                    uint16_t bytes) {
    append_uint16(out, type);
    append_uint16(out, bytes);
    out.insert(out.end(), value, value + bytes);
}

inline void put_tlv(std::vector<uint8_t>& out, uint16_t type, uint8_t fill, uint16_t bytes) {
    append_uint16(out, type);
    append_uint16(out, bytes);
    out.insert(out.end(), bytes, fill);
}

inline std::vector<uint8_t> tlv_area(uint16_t magic, const std::vector<uint8_t>& entries) {
    std::vector<uint8_t> out;
    append_uint16(out, magic);
    append_uint16(out, static_cast<uint16_t>(entries.size() + 4));
    out.insert(out.end(), entries.begin(), entries.end());
    return out;
}

}

#endif
