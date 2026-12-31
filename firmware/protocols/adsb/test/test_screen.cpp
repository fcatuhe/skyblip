#include <algorithm>
#include <cstdint>
#include <iterator>

#include "doctest/doctest.h"
#include "protocols/adsb/message.h"
#include "protocols/adsb/squitter.h"
#include "protocols/adsb/test/receiver.h"

using namespace skyblip;
using namespace skyblip::adsb;
using skyblip::wire::Status;

namespace {

constexpr uint32_t kAddress = 0x4840D6;

Status decode(const Squitter& frame) {
    Message message{};
    return receive(frame.bytes, kFrameBytes, Reception{0, -70, true}, message);
}

}

TEST_CASE("adsb screen: each format the decoder reads is kept under its own name" *
          doctest::test_suite("main")) {
    CHECK(screen(sealed(squitter(kAddress, 5, 4)).bytes) == Screened::Squitter);
    CHECK(screen(sealed(non_transponder(squitter(kAddress, 0, 4), 0)).bytes) == Screened::Squitter);
    CHECK(screen(sealed(non_transponder(squitter(kAddress, 0, 4), 1)).bytes) == Screened::Squitter);
    CHECK(screen(all_call(kAddress, 5).bytes) == Screened::AllCall);
    CHECK(screen(all_call(kAddress, 5, 0x13).bytes) == Screened::AllCall);
    for (uint8_t format : {0, 4, 16, 20})
        CHECK(screen(altitude_reply(kAddress, 4500, format).bytes) == Screened::Reply);
    for (uint8_t format : {5, 21})
        CHECK(screen(reply(kAddress, format, 0).bytes) == Screened::Reply);
}

TEST_CASE("adsb screen: a damaged squitter or DF11 fails the parity, an unread format the format") {
    Squitter extended = sealed(squitter(kAddress, 5, 4));
    flip_bit(extended, 60);
    CHECK(screen(extended.bytes) == Screened::Parity);
    for (uint8_t cf : {0, 1}) {
        Squitter es_nt = sealed(non_transponder(squitter(kAddress, 0, 4), cf));
        flip_bit(es_nt, 60);
        CHECK(screen(es_nt.bytes) == Screened::Parity);
    }
    Squitter acquisition = all_call(kAddress, 5);
    flip_bit(acquisition, 20);
    CHECK(screen(acquisition.bytes) == Screened::Parity);
    for (uint8_t cf = 2; cf < 8; cf++) {
        Squitter non_transponder_other = sealed(non_transponder(squitter(kAddress, 0, 4), cf));
        CHECK(screen(non_transponder_other.bytes) == Screened::Format);
    }
    for (uint8_t format : {1, 2, 3, 6, 7, 8, 9, 10, 12, 13, 14, 15, 19, 22, 23, 24, 31}) {
        Squitter frame;
        set_frame_bits(frame, 1, 5, format);
        CHECK(screen(frame.bytes) == Screened::Format);
    }
}

TEST_CASE("adsb screen: it refuses only what receive() refuses, over every format and noise") {
    uint32_t state = 0x2545F491u;
    for (int round = 0; round < 20000; round++) {
        Squitter frame;
        for (uint8_t& byte : frame.bytes) {
            state = state * 1664525u + 1013904223u;
            byte = static_cast<uint8_t>(state >> 24);
        }
        if (round % 4 == 1) seal(frame.bytes);
        if (round % 4 == 2) frame = all_call(state, 5, static_cast<uint8_t>(state & 0x7F));
        const Screened screened = screen(frame.bytes);
        const Status status = decode(frame);
        CAPTURE(round);
        if (status == Status::Ok) CHECK(kept(screened));
        if (screened == Screened::Parity) CHECK(status == Status::Crc);
        if (screened == Screened::Format) CHECK(status == Status::Unsupported);
    }
}

TEST_CASE("adsb screen: one flipped bit past the DF field is repaired to the sound frame") {
    const Squitter sound = sealed(squitter(kAddress, 5, 4));
    Squitter untouched = sound;
    CHECK(repair_bits(untouched.bytes) == 0);
    for (uint8_t bit = 6; bit <= 112; bit++) {
        Squitter damaged = sound;
        flip_bit(damaged, bit);
        CAPTURE(bit);
        REQUIRE(repair_bits(damaged.bytes) == 1);
        CHECK(std::equal(std::begin(damaged.bytes), std::end(damaged.bytes), sound.bytes));
    }
}

TEST_CASE("adsb screen: any two flipped bits past the DF field are repaired to the sound frame") {
    const Squitter sound = sealed(squitter(kAddress, 5, 4));
    for (uint8_t first = 6; first <= 112; first++) {
        for (uint8_t second = static_cast<uint8_t>(first + 1); second <= 112; second++) {
            Squitter damaged = sound;
            flip_bit(damaged, first);
            flip_bit(damaged, second);
            CAPTURE(first);
            CAPTURE(second);
            REQUIRE(repair_bits(damaged.bytes) == 2);
            REQUIRE(std::equal(std::begin(damaged.bytes), std::end(damaged.bytes), sound.bytes));
        }
    }
}

TEST_CASE("adsb screen: three flipped bits, a DF bit and an all-call are never repaired") {
    const Squitter sound = sealed(squitter(kAddress, 5, 4));
    Squitter thrice = sound;
    flip_bit(thrice, 40);
    flip_bit(thrice, 70);
    flip_bit(thrice, 100);
    const Squitter before = thrice;
    CHECK(repair_bits(thrice.bytes) == 0);
    CHECK(std::equal(std::begin(thrice.bytes), std::end(thrice.bytes), before.bytes));
    Squitter format = sound;
    flip_bit(format, 5);
    CHECK(repair_bits(format.bytes) == 0);
    Squitter acquisition = all_call(kAddress, 5);
    flip_bit(acquisition, 20);
    CHECK(repair_bits(acquisition.bytes) == 0);
}

TEST_CASE(
    "adsb screen: DF18 CF 0 and 1 repair one or two flipped bits without mutating into CF 2 to 7") {
    for (uint8_t cf : {0, 1}) {
        const Squitter sound = sealed(non_transponder(squitter(kAddress, 0, 4), cf));
        Squitter one = sound;
        flip_bit(one, 60);
        REQUIRE(repair_bits(one.bytes) == 1);
        CHECK(std::equal(std::begin(one.bytes), std::end(one.bytes), sound.bytes));

        Squitter cf_bit = sound;
        flip_bit(cf_bit, 8);
        REQUIRE(repair_bits(cf_bit.bytes) == 1);
        CHECK(std::equal(std::begin(cf_bit.bytes), std::end(cf_bit.bytes), sound.bytes));

        Squitter two = sound;
        flip_bit(two, 40);
        flip_bit(two, 90);
        REQUIRE(repair_bits(two.bytes) == 2);
        CHECK(std::equal(std::begin(two.bytes), std::end(two.bytes), sound.bytes));
    }
    const Squitter tis_b = sealed(non_transponder(squitter(kAddress, 0, 4), 2));
    Squitter looks_like_cf0 = tis_b;
    flip_bit(looks_like_cf0, 7);
    const Squitter before = looks_like_cf0;
    CHECK(repair_bits(looks_like_cf0.bytes) == 0);
    CHECK(
        std::equal(std::begin(looks_like_cf0.bytes), std::end(looks_like_cf0.bytes), before.bytes));
}
