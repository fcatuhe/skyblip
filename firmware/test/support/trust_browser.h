#ifndef SKYBLIP_TEST_SUPPORT_TRUST_BROWSER_H
#define SKYBLIP_TEST_SUPPORT_TRUST_BROWSER_H

#include <cstdint>
#include <string>

#include "core/comms/link_registry.h"
#include "core/crypto/ed25519.h"
#include "core/identity/messages.h"
#include "core/util/span.h"
#include "simulator/world/hex.h"

namespace skyblip {

inline std::string hex_text(ConstByteSpan bytes) {
    std::string out(2 * bytes.size(), '0');
    hex::write(bytes, out.data());
    return out;
}

inline std::string trust_browser(const crypto::Ed25519::Seed& seed, const identity::Nonce& nonce,
                                 const std::string& label = {}) {
    std::string message = link::trust_browser_signed_over::kSignature;
    message.append(reinterpret_cast<const char*>(nonce.data()), nonce.size());
    const crypto::Ed25519::Signature signature = crypto::Ed25519::sign(
        seed, ConstByteSpan(reinterpret_cast<const uint8_t*>(message.data()), message.size()));
    const crypto::Ed25519::PublicKey key = crypto::Ed25519::public_key_of(seed);
    std::string frame = "{\"command\":\"trust_browser\",\"key\":\"" +
                        hex_text(ConstByteSpan(key.data(), key.size())) + "\",\"signature\":\"" +
                        hex_text(ConstByteSpan(signature.data(), signature.size())) + "\"";
    if (!label.empty()) frame += ",\"label\":\"" + label + "\"";
    return frame + "}";
}

}

#endif
