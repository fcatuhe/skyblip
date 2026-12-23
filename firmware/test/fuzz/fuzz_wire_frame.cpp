#include <fuzzer/FuzzedDataProvider.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core/comms/wire_frame.h"

using namespace skyblip;
using namespace skyblip::comms;

namespace {

bool inbound_channel(WireChannel channel) {
    return channel == WireChannel::Config || channel == WireChannel::Log ||
           channel == WireChannel::Smp;
}

void verify_roundtrip(const WireFrame& frame) {
    if (frame.bytes == 0 || frame.bytes > kWireMaxPayloadBytes || !inbound_channel(frame.channel))
        std::abort();

    std::array<uint8_t, kWireMaxEncodedBytes> encoded{};
    const size_t written =
        encode_wire_frame(frame.channel, ConstByteSpan(frame.data.data(), frame.bytes),
                          ByteSpan(encoded.data(), encoded.size()));
    if (written == 0 || written > kWireMaxEncodedBytes || encoded[written - 1] != 0x00)
        std::abort();
    for (size_t i = 0; i + 1 < written; i++)
        if (encoded[i] == 0x00) std::abort();

    WireFrameDecoder check;
    WireFrame again{};
    for (size_t i = 0; i < written; i++) {
        const bool ready = check.feed(encoded[i], again);
        if (ready != (i + 1 == written)) std::abort();
    }
    if (check.dropped() != 0 || again.channel != frame.channel || again.bytes != frame.bytes ||
        std::memcmp(again.data.data(), frame.data.data(), frame.bytes) != 0)
        std::abort();
}

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    WireFrameDecoder decoder;
    WireFrame frame{};
    for (size_t i = 0; i < size; i++) {
        if (decoder.feed(data[i], frame)) verify_roundtrip(frame);
    }

    FuzzedDataProvider in(data, size);
    const uint8_t raw_channel = in.ConsumeIntegral<uint8_t>();
    const size_t out_cap = in.ConsumeIntegralInRange<size_t>(0, kWireMaxEncodedBytes);
    const bool mutate = in.ConsumeBool();
    const uint16_t mutate_at = in.ConsumeIntegral<uint16_t>();
    const uint8_t mutate_mask = in.ConsumeIntegral<uint8_t>();
    const std::vector<uint8_t> payload = in.ConsumeRemainingBytes<uint8_t>();

    static constexpr WireChannel kChannels[] = {WireChannel::Config, WireChannel::Nmea,
                                                WireChannel::Log, WireChannel::Smp};
    const WireChannel channel = (raw_channel & 0x80) != 0
                                    ? static_cast<WireChannel>(raw_channel & 0x07)
                                    : kChannels[raw_channel & 0x03];

    std::array<uint8_t, kWireMaxEncodedBytes> encoded{};
    const size_t written = encode_wire_frame(channel, ConstByteSpan(payload.data(), payload.size()),
                                             ByteSpan(encoded.data(), out_cap));
    if (written > out_cap) std::abort();
    if (written == 0) return 0;

    if (mutate && written > 0) encoded[mutate_at % written] ^= mutate_mask;

    WireFrameDecoder stream;
    WireFrame decoded{};
    bool saw = false;
    for (size_t i = 0; i < written; i++) {
        if (stream.feed(encoded[i], decoded)) {
            saw = true;
            verify_roundtrip(decoded);
        }
    }
    if (!mutate) {
        if (inbound_channel(channel)) {
            if (!saw || stream.dropped() != 0 || decoded.channel != channel ||
                decoded.bytes != payload.size() ||
                std::memcmp(decoded.data.data(), payload.data(), payload.size()) != 0)
                std::abort();
        } else {
            if (saw || stream.dropped() != 1) std::abort();
        }
    }
    return 0;
}
