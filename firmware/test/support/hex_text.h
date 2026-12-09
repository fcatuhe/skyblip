#ifndef SKYBLIP_TEST_SUPPORT_HEX_TEXT_H
#define SKYBLIP_TEST_SUPPORT_HEX_TEXT_H

#include <cstdint>
#include <string>
#include <vector>

#include "core/util/span.h"
#include "doctest/doctest.h"
#include "simulator/world/hex.h"

namespace skyblip {

inline std::string hex_text(ConstByteSpan bytes) {
    std::string out(2 * bytes.size(), '0');
    hex::write(bytes, out.data());
    return out;
}

inline std::vector<uint8_t> hex_bytes(const std::string& text) {
    std::vector<uint8_t> out(text.size() / 2);
    REQUIRE(hex::read(text.c_str(), ByteSpan(out.data(), out.size())));
    return out;
}

}

#endif
