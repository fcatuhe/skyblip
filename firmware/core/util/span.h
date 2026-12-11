#ifndef SKYBLIP_CORE_UTIL_SPAN_H
#define SKYBLIP_CORE_UTIL_SPAN_H

#include <cstdint>
#include <span>

namespace skyblip {

using ByteSpan = std::span<uint8_t>;
using ConstByteSpan = std::span<const uint8_t>;

}

#endif
