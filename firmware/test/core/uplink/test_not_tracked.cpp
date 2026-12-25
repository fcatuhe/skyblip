#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "core/crypto/ed25519.h"
#include "core/uplink/not_tracked.h"
#include "doctest/doctest.h"
#include "protocols/adsl/packet.h"

using namespace skyblip;
using namespace skyblip::uplink;
using crypto::Ed25519;

namespace {

constexpr uint32_t kGeneratedUtcS = 1785628800;
constexpr uint32_t kDayS = 86400;
constexpr Ed25519::Seed kSeed{1, 2, 3, 4};

void put(std::vector<uint8_t>& out, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; i++) out.push_back(static_cast<uint8_t>(value >> (8 * i)));
}

std::vector<uint8_t> unsigned_list(const std::vector<uint32_t>& entries) {
    std::vector<uint8_t> out{'S', 'K', 'P', 'N', 1, 0, 0, 0};
    put(out, kGeneratedUtcS, 4);
    put(out, static_cast<uint32_t>(entries.size()), 2);
    put(out, 0, 2);
    for (const uint32_t entry : entries) put(out, entry, 4);
    return out;
}

std::vector<uint8_t> sealed(std::vector<uint8_t> out, const Ed25519::Seed& seed = kSeed) {
    const Ed25519::Signature signature = Ed25519::sign(seed, out);
    out.insert(out.end(), signature.begin(), signature.end());
    return out;
}

std::vector<uint8_t> list_of(const std::vector<uint32_t>& entries) {
    return sealed(unsigned_list(entries));
}

Status loaded(NotTrackedList& list, const std::vector<uint8_t>& blob) {
    return list.load(blob, Ed25519::public_key_of(kSeed));
}

}

TEST_CASE("not tracked: a signed list blocks the addresses it names, table and all" *
          doctest::test_suite("main")) {
    NotTrackedList list;
    REQUIRE(loaded(list, list_of({0x05000001, 0x054CA123, 0x06DDF99F, 0x07FFFFFF})) == Status::Ok);
    CHECK(list.count() == 4);
    CHECK(list.generated_utc_s() == kGeneratedUtcS);
    CHECK(list.blocked(adsl::kAddressTableIcao, 0x000001));
    CHECK(list.blocked(adsl::kAddressTableIcao, 0x4CA123));
    CHECK(list.blocked(adsl::kAddressTableFlarm, 0xDDF99F));
    CHECK(list.blocked(adsl::kAddressTableOgnTracker, 0xFFFFFF));
    CHECK_FALSE(list.blocked(adsl::kAddressTableIcao, 0xDDF99F));
    CHECK_FALSE(list.blocked(adsl::kAddressTableFlarm, 0xDDF99E));
    CHECK_FALSE(list.blocked(adsl::kAddressTableRandom, 0));
}

TEST_CASE("not tracked: a list signed by another key or changed in one byte is refused" *
          doctest::test_suite("main")) {
    NotTrackedList list;
    const std::vector<uint32_t> entries{0x054CA123, 0x06DDF99F};
    CHECK(loaded(list, sealed(unsigned_list(entries), Ed25519::Seed{9})) == Status::Mismatch);
    const std::vector<uint8_t> good = list_of(entries);
    for (size_t at = 0; at < good.size(); at++) {
        CAPTURE(at);
        std::vector<uint8_t> changed = good;
        changed[at] ^= 0x01;
        CHECK(loaded(list, changed) != Status::Ok);
    }
    CHECK_FALSE(list.loaded());
}

TEST_CASE("not tracked: a list cut short or run on is refused") {
    NotTrackedList list;
    const std::vector<uint8_t> good = list_of({0x054CA123, 0x06DDF99F});
    for (size_t bytes = 0; bytes < good.size(); bytes++) {
        CAPTURE(bytes);
        const std::vector<uint8_t> cut(good.begin(),
                                       good.begin() + static_cast<std::ptrdiff_t>(bytes));
        CHECK(loaded(list, cut) == Status::Invalid);
    }
    std::vector<uint8_t> longer = good;
    longer.push_back(0);
    CHECK(loaded(list, longer) == Status::Invalid);
}

TEST_CASE("not tracked: a properly signed list of the wrong shape is still refused") {
    NotTrackedList list;
    CHECK(loaded(list, list_of({0x06DDF99F, 0x054CA123})) == Status::Invalid);
    CHECK(loaded(list, list_of({0x054CA123, 0x054CA123})) == Status::Invalid);
    CHECK(loaded(list, list_of({0x454CA123})) == Status::Invalid);
    for (const size_t at : {0, 5, 6, 7, 14, 15}) {
        CAPTURE(at);
        std::vector<uint8_t> body = unsigned_list({0x054CA123});
        body[at] = 'X';
        CHECK(loaded(list, sealed(body)) == Status::Invalid);
    }
    std::vector<uint8_t> later = unsigned_list({0x054CA123});
    later[4] = 2;
    CHECK(loaded(list, sealed(later)) == Status::Unsupported);
}

TEST_CASE("not tracked: a list holds 2048 entries, and one more is refused") {
    std::vector<uint32_t> entries;
    for (uint32_t i = 0; i < NotTrackedList::kMaxEntries; i++)
        entries.push_back(0x05000000 + 3 * i);
    NotTrackedList list;
    const std::vector<uint8_t> full = list_of(entries);
    CHECK(full.size() == NotTrackedList::kMaxBytes);
    REQUIRE(loaded(list, full) == Status::Ok);
    for (const uint32_t entry : entries) {
        REQUIRE(list.blocked(adsl::kAddressTableIcao, entry & 0xFFFFFF));
        REQUIRE_FALSE(list.blocked(adsl::kAddressTableIcao, (entry & 0xFFFFFF) + 1));
    }
    entries.push_back(0x06000000);
    CHECK(loaded(list, list_of(entries)) == Status::Full);
}

TEST_CASE("not tracked: an empty list is a list, and blocks nobody") {
    NotTrackedList list;
    REQUIRE(loaded(list, list_of({})) == Status::Ok);
    CHECK(list.fresh(kGeneratedUtcS));
    CHECK_FALSE(list.blocked(0, 0));
}

TEST_CASE("not tracked: a list is fresh for 7 days, and up to a day ahead of the clock") {
    NotTrackedList list;
    CHECK_FALSE(list.fresh(kGeneratedUtcS));
    REQUIRE(loaded(list, list_of({0x054CA123})) == Status::Ok);
    CHECK(list.fresh(kGeneratedUtcS));
    CHECK(list.fresh(kGeneratedUtcS + 7 * kDayS));
    CHECK_FALSE(list.fresh(kGeneratedUtcS + 7 * kDayS + 1));
    CHECK(list.fresh(kGeneratedUtcS - kDayS));
    CHECK_FALSE(list.fresh(kGeneratedUtcS - kDayS - 1));
    CHECK_FALSE(list.fresh(0));
}

TEST_CASE("not tracked: a refused list leaves the one before it in force") {
    NotTrackedList list;
    REQUIRE(loaded(list, list_of({0x054CA123})) == Status::Ok);
    std::vector<uint8_t> forged = list_of({0x06000001, 0x06000002});
    forged.back() ^= 0x80;
    CHECK(loaded(list, forged) == Status::Mismatch);
    CHECK(list.count() == 1);
    CHECK(list.blocked(adsl::kAddressTableIcao, 0x4CA123));
    CHECK_FALSE(list.blocked(adsl::kAddressTableFlarm, 1));
    REQUIRE(loaded(list, list_of({})) == Status::Ok);
    CHECK_FALSE(list.blocked(adsl::kAddressTableIcao, 0x4CA123));
}

TEST_CASE("not tracked: a binary built and signed by the Rails server loads verbatim") {
    const Ed25519::PublicKey server_key{0x58, 0x82, 0xd8, 0xd6, 0xe9, 0x82, 0xe1, 0xe7,
                                        0x17, 0x9d, 0xde, 0xc5, 0x4a, 0x2c, 0x04, 0xc7,
                                        0x9b, 0x5b, 0x21, 0x6f, 0xb2, 0xc2, 0x8b, 0xf8,
                                        0x46, 0xd0, 0xfb, 0xe8, 0x20, 0xb5, 0x5a, 0x0f};
    const std::vector<uint8_t> server_blob{
        0x53, 0x4b, 0x50, 0x4e, 0x01, 0x00, 0x00, 0x00, 0x80, 0x4d, 0x2b, 0x6b, 0x03, 0x00,
        0x00, 0x00, 0x23, 0xa1, 0x4c, 0x05, 0x34, 0x12, 0xdd, 0x06, 0x03, 0x02, 0x01, 0x07,
        0xe2, 0xb3, 0x79, 0x76, 0x05, 0x06, 0xce, 0x6b, 0x3b, 0xb7, 0x5e, 0x5d, 0x8a, 0x83,
        0x46, 0x6a, 0xb1, 0x49, 0x87, 0x60, 0x37, 0xff, 0x95, 0x79, 0xc5, 0x50, 0x9d, 0x0e,
        0xe6, 0xa9, 0x1e, 0x16, 0xe7, 0x82, 0xa7, 0x42, 0xbe, 0xa3, 0xf8, 0xa9, 0x41, 0x94,
        0x74, 0x76, 0x83, 0x7e, 0x98, 0x5d, 0xeb, 0xc7, 0xed, 0xc8, 0x67, 0x35, 0x94, 0x9c,
        0x17, 0x7e, 0x2f, 0x01, 0x70, 0x0c, 0xe2, 0x0f};
    NotTrackedList list;
    REQUIRE(list.load(server_blob, server_key) == Status::Ok);
    CHECK(list.generated_utc_s() == 0x6b2b4d80);
    CHECK(list.count() == 3);
    CHECK(list.blocked(adsl::kAddressTableIcao, 0x4CA123));
    CHECK(list.blocked(adsl::kAddressTableFlarm, 0xDD1234));
    CHECK(list.blocked(adsl::kAddressTableOgnTracker, 0x010203));
    CHECK_FALSE(list.blocked(adsl::kAddressTableIcao, 0xDD1234));
}
