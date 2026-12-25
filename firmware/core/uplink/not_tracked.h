#ifndef SKYBLIP_CORE_UPLINK_NOT_TRACKED_H
#define SKYBLIP_CORE_UPLINK_NOT_TRACKED_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/crypto/ed25519.h"
#include "core/util/result.h"
#include "core/util/span.h"

namespace skyblip::uplink {

class NotTrackedList {
   public:
    static constexpr uint8_t kFormatVersion = 1;
    static constexpr size_t kHeaderBytes = 16;
    static constexpr size_t kEntryBytes = 4;
    static constexpr size_t kMaxEntries = 2048;
    static constexpr size_t kMaxBytes =
        kHeaderBytes + kMaxEntries * kEntryBytes + crypto::Ed25519::kSignatureBytes;
    static constexpr uint32_t kListMaxAgeDays = 7;
    static constexpr uint32_t kListMaxLeadDays = 1;

    Status load(ConstByteSpan blob, const crypto::Ed25519::PublicKey& key);

    bool fresh(uint32_t now_utc_s) const;
    bool blocked(uint8_t address_mapping_table, uint32_t address) const;

    bool loaded() const { return loaded_; }
    uint32_t generated_utc_s() const { return generated_utc_s_; }
    size_t count() const { return count_; }

   private:
    std::array<uint32_t, kMaxEntries> entries_{};
    size_t count_{0};
    uint32_t generated_utc_s_{0};
    bool loaded_{false};
};

}

#endif
