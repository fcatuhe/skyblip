#include <array>
#include <cstring>

#include "doctest/doctest.h"
#include "protocols/adsl/uplink.h"
#include "protocols/adsl_edge/callsign_uplink.h"

using namespace skyblip;

TEST_CASE("adsl_edge callsign uplink: encodes and decodes up to 15 callsigns with RS FEC" *
          doctest::test_suite("main")) {
    adsl_edge::CallsignUplink codec;
    std::array<adsl_edge::CallsignRecord, adsl_edge::kCallsignUplinkMaxTargets> sent{};
    for (int i = 0; i < adsl_edge::kCallsignUplinkMaxTargets; i++) {
        sent[static_cast<size_t>(i)].address = 0x4CA100u + static_cast<uint32_t>(i);
        sent[static_cast<size_t>(i)].address_mapping_table = i % 2 == 0 ? 5 : 6;
        char text[9] = {'F', '-', 'C', 'A', static_cast<char>('A' + i), '\0', '\0', '\0', '\0'};
        std::memcpy(sent[static_cast<size_t>(i)].callsign, text, sizeof(text));
    }

    uint8_t packet[1 + adsl::kUplinkMaxLength]{};
    REQUIRE(codec.encode(0x000012, 58, sent.data(), adsl_edge::kCallsignUplinkMaxTargets, packet) ==
            wire::Status::Ok);

    packet[10] ^= 0xFF;
    packet[40] ^= 0x55;
    packet[80] ^= 0xAA;

    std::array<adsl_edge::CallsignRecord, adsl_edge::kCallsignUplinkMaxTargets> heard{};
    adsl_edge::CallsignUplinkStatistics stats{};
    REQUIRE(codec.decode(packet, sizeof(packet), heard.data(), adsl_edge::kCallsignUplinkMaxTargets,
                         stats) == wire::Status::Ok);
    CHECK(stats.targets == adsl_edge::kCallsignUplinkMaxTargets);
    CHECK(stats.corrected == 3);
    CHECK(stats.rejected == 0);
    for (int i = 0; i < adsl_edge::kCallsignUplinkMaxTargets; i++) {
        CHECK(heard[static_cast<size_t>(i)].address == sent[static_cast<size_t>(i)].address);
        CHECK(heard[static_cast<size_t>(i)].address_mapping_table ==
              sent[static_cast<size_t>(i)].address_mapping_table);
        CHECK(std::strcmp(heard[static_cast<size_t>(i)].callsign,
                          sent[static_cast<size_t>(i)].callsign) == 0);
    }
}

TEST_CASE("adsl_edge callsign uplink: traffic uplink rejects it cleanly and vice versa" *
          doctest::test_suite("main")) {
    adsl_edge::CallsignUplink callsign_codec;
    adsl::Uplink traffic_codec;

    adsl_edge::CallsignRecord record{0x4CA123, 5, "RYR123"};
    uint8_t callsign_packet[1 + adsl::kUplinkMaxLength]{};
    REQUIRE(callsign_codec.encode(0x000012, 58, &record, 1, callsign_packet) == wire::Status::Ok);

    adsl::Packet traffic_heard[adsl::kUplinkMaxTargets]{};
    adsl::UplinkStatistics traffic_stats{};
    CHECK(traffic_codec.decode(callsign_packet, sizeof(callsign_packet), traffic_heard,
                               adsl::kUplinkMaxTargets, traffic_stats) != wire::Status::Ok);

    adsl::Packet target{};
    adsl::Traffic body{};
    body.address = 0x4CA123;
    body.position_valid = true;
    body.latitude_1e7 = 485000000;
    body.longitude_1e7 = 85000000;
    adsl::encode_traffic(target, 5, body);
    uint8_t traffic_packet[1 + adsl::kUplinkMaxLength]{};
    REQUIRE(traffic_codec.encode(0x000012, 58, &target, 1, traffic_packet) == wire::Status::Ok);

    adsl_edge::CallsignRecord callsign_heard[adsl_edge::kCallsignUplinkMaxTargets]{};
    adsl_edge::CallsignUplinkStatistics callsign_stats{};
    CHECK(callsign_codec.decode(traffic_packet, sizeof(traffic_packet), callsign_heard,
                                adsl_edge::kCallsignUplinkMaxTargets,
                                callsign_stats) != wire::Status::Ok);
}

TEST_CASE("adsl_edge callsign uplink: rejects empty, invalid characters, and bad FEC") {
    adsl_edge::CallsignUplink codec;
    uint8_t packet[1 + adsl::kUplinkMaxLength]{};
    adsl_edge::CallsignRecord bad{0x4CA123, 5, "f-abc"};
    CHECK(codec.encode(0x000012, 58, &bad, 1, packet) == wire::Status::Invalid);
    adsl_edge::CallsignRecord empty{0x4CA123, 5, ""};
    CHECK(codec.encode(0x000012, 58, &empty, 1, packet) == wire::Status::Invalid);
    CHECK(codec.encode(0x000012, 58, &bad, 0, packet) == wire::Status::Full);

    adsl_edge::CallsignRecord good{0x4CA123, 5, "F-JXYZ"};
    REQUIRE(codec.encode(0x000012, 58, &good, 1, packet) == wire::Status::Ok);
    for (int i = 2; i < 24; i++) packet[i] ^= 0xFF;
    adsl_edge::CallsignRecord heard[1]{};
    adsl_edge::CallsignUplinkStatistics stats{};
    CHECK(codec.decode(packet, sizeof(packet), heard, 1, stats) == wire::Status::Crc);
}
