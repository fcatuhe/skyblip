#include "core/uplink/not_tracked.h"

#include <algorithm>
#include <iterator>
#include <span>

#include "protocols/common/little_endian.h"

namespace skyblip::uplink {

namespace {

constexpr uint8_t kMagic[4] = {'S', 'K', 'P', 'N'};
constexpr size_t kVersionAt = 4;
constexpr size_t kReservedAt = 5;
constexpr size_t kGeneratedAt = 8;
constexpr size_t kCountAt = 12;
constexpr size_t kPaddingAt = 14;
constexpr uint32_t kLargestEntry = 0x3FFFFFFF;
constexpr int64_t kSecondsPerDay = 86400;

bool all_zero(ConstByteSpan bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](uint8_t byte) { return byte == 0; });
}

constexpr uint32_t entry_of(uint8_t address_mapping_table, uint32_t address) {
    return ((uint32_t{address_mapping_table} & 0x3Fu) << 24) | (address & 0xFFFFFFu);
}

bool strictly_ascending(ConstByteSpan entries) {
    uint32_t before = 0;
    for (size_t at = 0; at < entries.size(); at += NotTrackedList::kEntryBytes) {
        const uint32_t entry = wire::get_uint32(entries.data() + at);
        if (entry > kLargestEntry || (at != 0 && entry <= before)) return false;
        before = entry;
    }
    return true;
}

}

Status NotTrackedList::load(ConstByteSpan blob, const crypto::Ed25519::PublicKey& key) {
    constexpr size_t kSignatureBytes = crypto::Ed25519::kSignatureBytes;
    if (blob.size() < kHeaderBytes + kSignatureBytes) return Status::Invalid;
    if (!std::equal(std::begin(kMagic), std::end(kMagic), blob.begin())) return Status::Invalid;
    if (blob[kVersionAt] != kFormatVersion) return Status::Unsupported;
    if (!all_zero(blob.subspan(kReservedAt, kGeneratedAt - kReservedAt)) ||
        !all_zero(blob.subspan(kPaddingAt, kHeaderBytes - kPaddingAt)))
        return Status::Invalid;

    const size_t count = wire::get_uint16(blob.data() + kCountAt);
    if (count > kMaxEntries) return Status::Full;
    const size_t signed_bytes = kHeaderBytes + count * kEntryBytes;
    if (blob.size() != signed_bytes + kSignatureBytes) return Status::Invalid;
    const ConstByteSpan entries = blob.subspan(kHeaderBytes, count * kEntryBytes);
    if (!strictly_ascending(entries)) return Status::Invalid;

    crypto::Ed25519::Signature signature{};
    std::copy_n(blob.data() + signed_bytes, kSignatureBytes, signature.begin());
    if (!crypto::Ed25519::verify(signature, key, blob.first(signed_bytes))) return Status::Mismatch;

    for (size_t i = 0; i < count; i++)
        entries_[i] = wire::get_uint32(entries.data() + i * kEntryBytes);
    count_ = count;
    generated_utc_s_ = wire::get_uint32(blob.data() + kGeneratedAt);
    loaded_ = true;
    return Status::Ok;
}

bool NotTrackedList::fresh(uint32_t now_utc_s) const {
    if (!loaded_) return false;
    const int64_t age_s = int64_t{now_utc_s} - generated_utc_s_;
    return age_s <= kListMaxAgeDays * kSecondsPerDay &&
           age_s >= -(kListMaxLeadDays * kSecondsPerDay);
}

bool NotTrackedList::blocked(uint8_t address_mapping_table, uint32_t address) const {
    const std::span<const uint32_t> listed(entries_.data(), count_);
    return std::binary_search(listed.begin(), listed.end(),
                              entry_of(address_mapping_table, address));
}

}
