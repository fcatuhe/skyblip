#include "core/dfu/channel.h"
#include "doctest/doctest.h"

using namespace skyblip;

TEST_CASE("dfu channel: a choice comes back from its record, with its time or without one") {
    for (const dfu::ChannelChoice choice :
         {dfu::ChannelChoice{dfu::Channel::Development, UINT32_MAX},
          dfu::ChannelChoice{dfu::Channel::Release, std::nullopt}}) {
        uint8_t blob[dfu::kChannelRecordBytes];
        REQUIRE(dfu::to_blob(choice, blob, sizeof(blob)) == dfu::kChannelRecordBytes);
        dfu::ChannelChoice read{dfu::Channel::Beta, 1};
        REQUIRE(dfu::from_blob(blob, sizeof(blob), read));
        CHECK(read == choice);
    }
}

TEST_CASE("dfu channel: a torn record, or one naming a channel the firmware lacks, is not read") {
    uint8_t blob[dfu::kChannelRecordBytes];
    dfu::to_blob(dfu::ChannelChoice{dfu::Channel::Beta, 7}, blob, sizeof(blob));
    dfu::ChannelChoice read;
    CHECK_FALSE(dfu::from_blob(blob, sizeof(blob) - 1, read));
    blob[1] ^= 0x01;
    CHECK_FALSE(dfu::from_blob(blob, sizeof(blob), read));

    const uint8_t unknown[dfu::kChannelPayloadBytes] = {4, 0, 0, 0, 0, 0};
    settings::seal(dfu::kChannelRecordVersion, unknown, sizeof(unknown), blob, sizeof(blob));
    CHECK_FALSE(dfu::from_blob(blob, sizeof(blob), read));
    CHECK(read == dfu::ChannelChoice{});
    CHECK(dfu::to_blob(dfu::ChannelChoice{}, blob, sizeof(blob) - 1) == 0);
}
