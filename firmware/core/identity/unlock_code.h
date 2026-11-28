#ifndef SKYBLIP_CORE_IDENTITY_UNLOCK_CODE_H
#define SKYBLIP_CORE_IDENTITY_UNLOCK_CODE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/crypto/ed25519.h"
#include "core/identity/messages.h"

namespace skyblip::identity {

constexpr uint16_t kFirstSerial = 1;

struct UnlockCode {
    uint16_t serial{0};
    Nonce nonce{};
    Ed25519::Signature signature{};
};

constexpr size_t kUnlockCodeBytes = 2 + kNonceBytes + Ed25519::kSignatureBytes;
constexpr size_t kUnlockPageBytes = (kUnlockCodeBytes + 3) / 4 * 4;
using UnlockPage = std::array<uint8_t, kUnlockPageBytes>;

UnlockPage page_of(const UnlockCode& code);
std::optional<UnlockCode> code_on(const UnlockPage& page);

}

#endif
