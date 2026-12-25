#ifndef SKYBLIP_CORE_COMMS_WIRE_FRAME_H
#define SKYBLIP_CORE_COMMS_WIRE_FRAME_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/util/span.h"

namespace skyblip::comms {

enum class WireChannel : uint8_t { Config = 0x00, Log = 0x02, Smp = 0x04 };

constexpr size_t kWireMaxPayloadBytes = 495;
constexpr size_t kWireOverheadBytes = 5;
constexpr size_t kWireMaxRawBytes = kWireMaxPayloadBytes + kWireOverheadBytes;
constexpr size_t kWireMaxEncodedBytes = kWireMaxRawBytes + (kWireMaxRawBytes + 253) / 254 + 1;

size_t encode_wire_frame(WireChannel channel, ConstByteSpan payload, ByteSpan out);

struct WireFrame {
    WireChannel channel{WireChannel::Config};
    uint16_t bytes{0};
    std::array<uint8_t, kWireMaxPayloadBytes> data{};
};

class WireFrameDecoder {
   public:
    void reset();
    bool feed(uint8_t byte, WireFrame& out);
    void note_drop() { dropped_++; }
    uint32_t dropped() const { return dropped_; }

   private:
    std::array<uint8_t, kWireMaxRawBytes> raw_{};
    uint16_t bytes_{0};
    uint8_t remaining_{0};
    bool pending_zero_{false};
    bool in_frame_{false};
    bool failed_{false};
    uint32_t dropped_{0};
};

}

#endif
