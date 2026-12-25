#ifndef SKYBLIP_TEST_SUPPORT_INSTALL_TRUST_H
#define SKYBLIP_TEST_SUPPORT_INSTALL_TRUST_H

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "core/comms/install_trust.h"
#include "core/crypto/ed25519.h"
#include "core/util/crc32.h"
#include "protocols/common/little_endian.h"

namespace skyblip {

class InstalledSlot {
   public:
    static constexpr uint32_t kSlotBytes = 0xB5000;
    static constexpr uint32_t kHeaderBytes = 0x200;
    static constexpr uint32_t kImageBytes = 0x6C1A4;
    static constexpr uint16_t kTlvTotal = 152;
    static constexpr uint32_t kPage = 0x6D000;

    static std::vector<uint8_t> record(const crypto::Ed25519::PublicKey& key,
                                       const std::string& label) {
        std::vector<uint8_t> out(comms::kInstallTrustRecordBytes, 0);
        std::memcpy(out.data(), comms::kInstallTrustMagic, comms::kInstallTrustMagicBytes);
        std::memcpy(out.data() + 16, key.data(), key.size());
        out[48] = static_cast<uint8_t>(label.size());
        std::memcpy(out.data() + 49, label.data(), label.size());
        wire::put_uint32(out.data() + 73, crc32(out.data(), 73));
        return out;
    }

    static std::vector<uint8_t> slot(const std::vector<uint8_t>& trust_record) {
        std::vector<uint8_t> out(kSlotBytes, 0xFF);
        wire::put_uint32(out.data(), 0x96f3b83d);
        wire::put_uint16(out.data() + 8, kHeaderBytes);
        wire::put_uint16(out.data() + 10, 0);
        wire::put_uint32(out.data() + 12, kImageBytes);
        wire::put_uint16(out.data() + kHeaderBytes + kImageBytes, 0x6907);
        wire::put_uint16(out.data() + kHeaderBytes + kImageBytes + 2, kTlvTotal);
        std::memcpy(out.data() + kPage, trust_record.data(), trust_record.size());
        return out;
    }
};

}

#endif
