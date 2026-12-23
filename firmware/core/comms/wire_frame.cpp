#include "core/comms/wire_frame.h"

#include <cstring>

#include "core/util/crc32.h"
#include "protocols/common/little_endian.h"

namespace skyblip::comms {

namespace {

bool valid_channel(uint8_t raw) {
    return raw == static_cast<uint8_t>(WireChannel::Config) ||
           raw == static_cast<uint8_t>(WireChannel::Nmea) ||
           raw == static_cast<uint8_t>(WireChannel::Log) ||
           raw == static_cast<uint8_t>(WireChannel::Smp);
}

bool valid_inbound_channel(uint8_t raw) {
    return raw == static_cast<uint8_t>(WireChannel::Config) ||
           raw == static_cast<uint8_t>(WireChannel::Log) ||
           raw == static_cast<uint8_t>(WireChannel::Smp);
}

}

size_t encode_wire_frame(WireChannel channel, ConstByteSpan payload, ByteSpan out) {
    const uint8_t channel_byte = static_cast<uint8_t>(channel);
    if (!valid_channel(channel_byte) || payload.empty() || payload.size() > kWireMaxPayloadBytes ||
        out.size() < 2)
        return 0;

    uint32_t crc = crc32(&channel_byte, 1);
    crc = crc32(payload.data(), payload.size(), crc ^ 0xFFFFFFFFu);
    uint8_t trailer[4];
    wire::put_uint32(trailer, crc);

    const size_t raw_total = 1 + payload.size() + sizeof(trailer);
    size_t raw_index = 0;
    size_t code_index = 0;
    size_t write_index = 1;
    uint8_t code = 1;

    auto push = [&](uint8_t byte) -> bool {
        raw_index++;
        if (byte == 0) {
            out[code_index] = code;
            if (write_index >= out.size()) return false;
            code_index = write_index++;
            code = 1;
            return true;
        }
        if (write_index >= out.size()) return false;
        out[write_index++] = byte;
        code++;
        if (code == 0xFF && raw_index < raw_total) {
            out[code_index] = code;
            if (write_index >= out.size()) return false;
            code_index = write_index++;
            code = 1;
        }
        return true;
    };

    if (!push(channel_byte)) return 0;
    for (uint8_t byte : payload)
        if (!push(byte)) return 0;
    for (uint8_t byte : trailer)
        if (!push(byte)) return 0;

    out[code_index] = code;
    if (write_index >= out.size()) return 0;
    out[write_index++] = 0x00;
    return write_index;
}

void WireFrameDecoder::reset() {
    bytes_ = 0;
    remaining_ = 0;
    pending_zero_ = false;
    in_frame_ = false;
    failed_ = false;
}

bool WireFrameDecoder::feed(uint8_t byte, WireFrame& out) {
    if (byte == 0x00) {
        if (!in_frame_) return false;
        const bool cobs_ok = !failed_ && remaining_ == 0;
        const uint16_t raw_bytes = bytes_;
        reset();
        if (!cobs_ok || raw_bytes <= kWireOverheadBytes) {
            dropped_++;
            return false;
        }
        const size_t body_bytes = static_cast<size_t>(raw_bytes) - 4;
        const uint32_t expected_crc = wire::get_uint32(raw_.data() + body_bytes);
        if (crc32(raw_.data(), body_bytes) != expected_crc || !valid_inbound_channel(raw_[0])) {
            dropped_++;
            return false;
        }
        out.channel = static_cast<WireChannel>(raw_[0]);
        out.bytes = static_cast<uint16_t>(raw_bytes - kWireOverheadBytes);
        std::memcpy(out.data.data(), raw_.data() + 1, out.bytes);
        return true;
    }

    in_frame_ = true;
    if (failed_) return false;

    if (remaining_ == 0) {
        if (pending_zero_) {
            if (bytes_ >= kWireMaxRawBytes) {
                failed_ = true;
                return false;
            }
            raw_[bytes_++] = 0x00;
        }
        remaining_ = static_cast<uint8_t>(byte - 1);
        pending_zero_ = byte < 0xFF;
    } else {
        if (bytes_ >= kWireMaxRawBytes) {
            failed_ = true;
            return false;
        }
        raw_[bytes_++] = byte;
        remaining_--;
    }
    return false;
}

}
