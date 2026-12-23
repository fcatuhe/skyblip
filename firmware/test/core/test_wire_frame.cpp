#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/comms/wire_frame.h"
#include "doctest/doctest.h"
#include "simulator/world/json.h"
#include "test/support/hex_text.h"

using namespace skyblip;
using namespace skyblip::comms;

namespace {

std::string read_file(const char* path) {
    std::FILE* file = std::fopen(path, "rb");
    REQUIRE_MESSAGE(file != nullptr, "cannot open ", path);
    std::string text;
    char chunk[512];
    size_t count = 0;
    while ((count = std::fread(chunk, 1, sizeof(chunk), file)) > 0) text.append(chunk, count);
    std::fclose(file);
    return text;
}

std::string json_string(const simulator::json::Reader& reader, const char* key) {
    char value[1200] = {0};
    REQUIRE_MESSAGE(reader.read_string(key, value, sizeof(value)), "no key ", key);
    return value;
}

bool decode_all(WireFrameDecoder& decoder, ConstByteSpan bytes, WireFrame& out,
                size_t* produced = nullptr) {
    size_t count = 0;
    bool last = false;
    for (uint8_t byte : bytes) {
        if (decoder.feed(byte, out)) {
            count++;
            last = true;
        }
    }
    if (produced != nullptr) *produced = count;
    return last;
}

}

TEST_CASE("wire frame: shared golden vectors encode and decode identically") {
    const std::string text = read_file("../schemas/wire_frame.v1.vectors.json");
    const std::vector<std::string> frames = simulator::json::objects_in_array(text, "frames");
    REQUIRE_FALSE(frames.empty());

    std::vector<uint8_t> first_valid_encoded;
    WireChannel first_valid_channel = WireChannel::Config;
    std::vector<uint8_t> first_valid_payload;

    for (const std::string& object : frames) {
        const simulator::json::Reader reader(object.data(), static_cast<int>(object.size()));
        const std::string name = json_string(reader, "name");
        uint32_t channel_raw = 0;
        bool inbound = false;
        REQUIRE(reader.read_unsigned("channel", channel_raw));
        REQUIRE(reader.read_boolean("inbound", inbound));
        const std::vector<uint8_t> payload = hex_bytes(json_string(reader, "payload"));
        const std::vector<uint8_t> expected = hex_bytes(json_string(reader, "encoded"));

        CAPTURE(name);
        std::array<uint8_t, kWireMaxEncodedBytes> encoded{};
        const size_t written = encode_wire_frame(static_cast<WireChannel>(channel_raw),
                                                 ConstByteSpan(payload.data(), payload.size()),
                                                 ByteSpan(encoded.data(), encoded.size()));
        REQUIRE(written == expected.size());
        CHECK(std::vector<uint8_t>(encoded.begin(),
                                   encoded.begin() + static_cast<ptrdiff_t>(written)) == expected);
        CHECK(encoded[written - 1] == 0x00);
        for (size_t i = 0; i + 1 < written; i++) CHECK(encoded[i] != 0x00);

        WireFrameDecoder decoder;
        WireFrame out{};
        size_t produced = 0;
        const bool ok =
            decode_all(decoder, ConstByteSpan(expected.data(), expected.size()), out, &produced);
        if (inbound) {
            REQUIRE(ok);
            CHECK(produced == 1);
            CHECK(decoder.dropped() == 0);
            CHECK(out.channel == static_cast<WireChannel>(channel_raw));
            REQUIRE(out.bytes == payload.size());
            CHECK(std::memcmp(out.data.data(), payload.data(), payload.size()) == 0);
            if (first_valid_encoded.empty()) {
                first_valid_encoded = expected;
                first_valid_channel = static_cast<WireChannel>(channel_raw);
                first_valid_payload = payload;
            }
        } else {
            CHECK_FALSE(ok);
            CHECK(produced == 0);
            CHECK(decoder.dropped() == 1);
        }
    }

    const std::vector<std::string> invalid = simulator::json::objects_in_array(text, "invalid");
    REQUIRE_FALSE(invalid.empty());
    REQUIRE_FALSE(first_valid_encoded.empty());

    for (const std::string& object : invalid) {
        const simulator::json::Reader reader(object.data(), static_cast<int>(object.size()));
        const std::string why = json_string(reader, "why");
        const std::vector<uint8_t> bad = hex_bytes(json_string(reader, "hex"));

        CAPTURE(why);
        WireFrameDecoder decoder;
        WireFrame out{};
        CHECK_FALSE(decode_all(decoder, ConstByteSpan(bad.data(), bad.size()), out));
        CHECK(decoder.dropped() == 1);

        REQUIRE(decode_all(
            decoder, ConstByteSpan(first_valid_encoded.data(), first_valid_encoded.size()), out));
        CHECK(decoder.dropped() == 1);
        CHECK(out.channel == first_valid_channel);
        REQUIRE(out.bytes == first_valid_payload.size());
        CHECK(std::memcmp(out.data.data(), first_valid_payload.data(),
                          first_valid_payload.size()) == 0);
    }
}

TEST_CASE(
    "wire frame: encoder refuses invalid channel, empty or oversized payload, or tight output") {
    std::array<uint8_t, kWireMaxEncodedBytes> out{};
    const uint8_t sample[] = {0x01, 0x02, 0x03};

    CHECK(encode_wire_frame(WireChannel::Config, ConstByteSpan{},
                            ByteSpan(out.data(), out.size())) == 0);

    std::array<uint8_t, kWireMaxPayloadBytes + 1> oversized{};
    oversized.fill(0xAA);
    CHECK(encode_wire_frame(WireChannel::Smp, ConstByteSpan(oversized.data(), oversized.size()),
                            ByteSpan(out.data(), out.size())) == 0);

    CHECK(encode_wire_frame(static_cast<WireChannel>(0x03), ConstByteSpan(sample, sizeof(sample)),
                            ByteSpan(out.data(), out.size())) == 0);
    CHECK(encode_wire_frame(static_cast<WireChannel>(0x05), ConstByteSpan(sample, sizeof(sample)),
                            ByteSpan(out.data(), out.size())) == 0);
    CHECK(encode_wire_frame(static_cast<WireChannel>(0xFF), ConstByteSpan(sample, sizeof(sample)),
                            ByteSpan(out.data(), out.size())) == 0);

    const size_t needed =
        encode_wire_frame(WireChannel::Config, ConstByteSpan(sample, sizeof(sample)),
                          ByteSpan(out.data(), out.size()));
    REQUIRE(needed > 0);
    for (size_t cap = 0; cap < needed; cap++) {
        CHECK(encode_wire_frame(WireChannel::Config, ConstByteSpan(sample, sizeof(sample)),
                                ByteSpan(out.data(), cap)) == 0);
    }
    CHECK(encode_wire_frame(WireChannel::Config, ConstByteSpan(sample, sizeof(sample)),
                            ByteSpan(out.data(), needed)) == needed);
}

TEST_CASE("wire frame: empty delimiters are ignored and back-to-back frames decode cleanly") {
    std::array<uint8_t, kWireMaxEncodedBytes> first{};
    std::array<uint8_t, kWireMaxEncodedBytes> second{};
    const uint8_t p1[] = {0x00, 0x00, 0x00};
    const uint8_t p2[] = {0xFF, 0x01, 0x02, 0x03};
    const size_t n1 = encode_wire_frame(WireChannel::Config, ConstByteSpan(p1, sizeof(p1)),
                                        ByteSpan(first.data(), first.size()));
    const size_t n2 = encode_wire_frame(WireChannel::Log, ConstByteSpan(p2, sizeof(p2)),
                                        ByteSpan(second.data(), second.size()));
    REQUIRE(n1 > 0);
    REQUIRE(n2 > 0);

    WireFrameDecoder decoder;
    WireFrame frame{};
    for (int i = 0; i < 5; i++) CHECK_FALSE(decoder.feed(0x00, frame));
    CHECK(decoder.dropped() == 0);

    REQUIRE(decode_all(decoder, ConstByteSpan(first.data(), n1), frame));
    CHECK(frame.channel == WireChannel::Config);
    REQUIRE(frame.bytes == sizeof(p1));
    CHECK(std::memcmp(frame.data.data(), p1, sizeof(p1)) == 0);

    CHECK_FALSE(decoder.feed(0x00, frame));
    CHECK_FALSE(decoder.feed(0x00, frame));

    REQUIRE(decode_all(decoder, ConstByteSpan(second.data(), n2), frame));
    CHECK(frame.channel == WireChannel::Log);
    REQUIRE(frame.bytes == sizeof(p2));
    CHECK(std::memcmp(frame.data.data(), p2, sizeof(p2)) == 0);
    CHECK(decoder.dropped() == 0);
}

TEST_CASE("wire frame: all-zero and all-0xFF payloads round-trip across COBS block boundaries") {
    const size_t sizes[] = {1, 249, 250, 254, 255, kWireMaxPayloadBytes};
    for (uint8_t fill : {uint8_t{0x00}, uint8_t{0xFF}}) {
        for (size_t length : sizes) {
            std::vector<uint8_t> payload(length, fill);
            std::array<uint8_t, kWireMaxEncodedBytes> encoded{};
            const size_t written =
                encode_wire_frame(WireChannel::Smp, ConstByteSpan(payload.data(), payload.size()),
                                  ByteSpan(encoded.data(), encoded.size()));
            REQUIRE(written > 0);
            REQUIRE(written <= kWireMaxEncodedBytes);

            WireFrameDecoder decoder;
            WireFrame out{};
            REQUIRE(decode_all(decoder, ConstByteSpan(encoded.data(), written), out));
            CHECK(decoder.dropped() == 0);
            CHECK(out.channel == WireChannel::Smp);
            REQUIRE(out.bytes == length);
            CHECK(std::memcmp(out.data.data(), payload.data(), length) == 0);
        }
    }
}

TEST_CASE("wire frame: reset drops partial input and long non-zero runs resync on zero") {
    std::array<uint8_t, kWireMaxEncodedBytes> encoded{};
    const uint8_t payload[] = {0x42, 0x99};
    const size_t written =
        encode_wire_frame(WireChannel::Config, ConstByteSpan(payload, sizeof(payload)),
                          ByteSpan(encoded.data(), encoded.size()));
    REQUIRE(written > 4);

    WireFrameDecoder decoder;
    WireFrame out{};
    for (size_t i = 0; i < 3; i++) CHECK_FALSE(decoder.feed(encoded[i], out));
    decoder.reset();
    CHECK(decoder.dropped() == 0);

    REQUIRE(decode_all(decoder, ConstByteSpan(encoded.data(), written), out));
    CHECK(decoder.dropped() == 0);
    REQUIRE(out.bytes == sizeof(payload));
    CHECK(std::memcmp(out.data.data(), payload, sizeof(payload)) == 0);

    for (int i = 0; i < 2000; i++) CHECK_FALSE(decoder.feed(0x55, out));
    CHECK_FALSE(decoder.feed(0x00, out));
    CHECK(decoder.dropped() == 1);

    REQUIRE(decode_all(decoder, ConstByteSpan(encoded.data(), written), out));
    CHECK(decoder.dropped() == 1);
    CHECK(out.channel == WireChannel::Config);
    REQUIRE(out.bytes == sizeof(payload));
}
