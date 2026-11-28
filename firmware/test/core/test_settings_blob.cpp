#include <cstdint>
#include <cstring>

#include "core/settings/blob.h"
#include "doctest/doctest.h"

using namespace skyblip;

namespace {

struct Payload {
    uint32_t address;
    uint8_t volume;
};

}

TEST_CASE("settings blob: a sealed payload opens as itself") {
    const Payload written{0x5BCAFE, 3};
    uint8_t blob[settings::blob_bytes(sizeof(Payload))]{};
    settings::seal(7, &written, sizeof(Payload), blob, sizeof(blob));

    CHECK(settings::blob_version(blob) == 7);

    Payload read{};
    REQUIRE(settings::open(blob, sizeof(blob), sizeof(Payload), &read) == Status::Ok);
    CHECK(read.address == written.address);
    CHECK(read.volume == written.volume);
}

TEST_CASE("settings blob: a flipped bit anywhere is refused, payload or version") {
    const Payload written{0x223344, 5};
    uint8_t blob[settings::blob_bytes(sizeof(Payload))]{};
    settings::seal(4, &written, sizeof(Payload), blob, sizeof(blob));

    for (size_t byte = 0; byte < sizeof(blob); byte++) {
        uint8_t corrupted[sizeof(blob)];
        std::memcpy(corrupted, blob, sizeof(blob));
        corrupted[byte] ^= 0x01;
        Payload read{};
        CHECK(settings::open(corrupted, sizeof(corrupted), sizeof(Payload), &read) == Status::Crc);
    }
}

TEST_CASE("settings blob: a blob shorter than its payload is refused, not read past") {
    const Payload written{1, 1};
    uint8_t blob[settings::blob_bytes(sizeof(Payload))]{};
    settings::seal(1, &written, sizeof(Payload), blob, sizeof(blob));

    Payload read{};
    CHECK(settings::open(blob, sizeof(blob) - 1, sizeof(Payload), &read) == Status::Crc);

    uint8_t small[4]{};
    settings::seal(1, &written, sizeof(Payload), small, sizeof(small));
    CHECK(small[0] == 0);
}

TEST_CASE("settings blob: the framing is checked whole without knowing the payload's layout") {
    const Payload written{0x5BCAFE, 3};
    uint8_t blob[settings::blob_bytes(sizeof(Payload))]{};
    settings::seal(200, &written, sizeof(Payload), blob, sizeof(blob));
    CHECK(settings::sealed(blob, sizeof(blob)));

    blob[2] ^= 0x01;
    CHECK_FALSE(settings::sealed(blob, sizeof(blob)));
    CHECK_FALSE(settings::sealed(blob, settings::kBlobOverhead - 1));
}
