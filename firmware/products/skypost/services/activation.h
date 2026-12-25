#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_ACTIVATION_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_ACTIVATION_H

#include <cstdint>
#include <optional>

#include "core/comms/identity_link.h"
#include "core/crypto/ed25519.h"
#include "core/dfu/update.h"
#include "core/identity/messages.h"
#include "core/identity/unit.h"
#include "core/identity/variant.h"
#include "core/settings/address.h"
#include "core/util/result.h"
#include "ports/dfu.h"
#include "ports/identity.h"
#include "ports/random.h"

namespace skyblip::skypost {

struct ChallengeReply {
    identity::Nonce unit_nonce{};
    identity::ServerKeyId server_key_id{};
};

struct RegistrationReply {
    identity::DeviceId device_id{};
    crypto::Ed25519::PublicKey public_key{};
    char version[dfu::kVersionTextBytes]{};
    identity::ServerKeyId server_key_id{};
    bool release{false};
    dfu::Product product{dfu::Product::Skypost};
    identity::Variant variant{identity::Variant::Deck};
    uint16_t bluetooth_tag{0};
    crypto::Ed25519::Signature signature{};
};

struct AttestationReply {
    dfu::Product product{dfu::Product::Skypost};
    identity::Variant variant{identity::Variant::Deck};
    char version[dfu::kVersionTextBytes]{};
    bool release{false};
    identity::DeviceId device_id{};
    crypto::Ed25519::Signature signature{};
};

class ActivationService {
   public:
    static constexpr uint32_t kNonceForgetMs = comms::IdentityLink::kNonceForgetMs;

    ActivationService(ports::Identity& port, ports::Random& random, ports::Dfu& dfu,
                      identity::Variant variant)
        : port_(port), unit_(port, random), dfu_(dfu), variant_(variant) {}

    void begin();
    void tick(uint32_t now_ms);

    Status challenge(uint32_t now_ms, ChallengeReply& out);
    Status register_unit(uint32_t now_ms, const identity::Nonce& server_nonce,
                         const crypto::Ed25519::Signature& server_signature,
                         RegistrationReply& out);
    Status unlock(uint32_t now_ms, uint16_t serial,
                  const crypto::Ed25519::Signature& server_signature);
    Status attest(const identity::Nonce& server_nonce, AttestationReply& out) const;

    bool activated() const { return unit_.activation().activated(); }
    std::optional<uint16_t> serial() const { return unit_.activation().serial; }
    settings::AirAddress address() const { return unit_.activation().address(); }
    static dfu::Product product() { return dfu::Product::Skypost; }
    identity::Variant variant() const { return variant_; }
    const identity::Unit& unit() const { return unit_; }
    const crypto::Ed25519::PublicKey& server_key() const { return port_.trusted_server_key(); }

   private:
    bool live(uint32_t now_ms) const;
    bool running_version_text(char* out, size_t capacity) const;

    ports::Identity& port_;
    identity::Unit unit_;
    ports::Dfu& dfu_;
    identity::Variant variant_;
    identity::Nonce unit_nonce_{};
    uint32_t opened_ms_{0};
    bool session_open_{false};
};

}

#endif
