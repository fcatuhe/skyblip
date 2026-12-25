#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_ACTIVATION_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_ACTIVATION_H

#include <cstdint>
#include <optional>

#include "core/comms/identity_frames.h"
#include "core/comms/identity_link.h"
#include "core/crypto/ed25519.h"
#include "core/dfu/update.h"
#include "core/events/link.h"
#include "core/identity/messages.h"
#include "core/identity/unit.h"
#include "core/identity/variant.h"
#include "core/settings/address.h"
#include "core/util/result.h"
#include "ports/dfu.h"
#include "ports/identity.h"
#include "ports/random.h"

namespace skyblip::skypost {

using ChallengeReply = comms::ChallengeFrame;
using RegistrationReply = comms::RegistrationFrame;
using AttestationReply = comms::AttestationFrame;
using IdentityReply = comms::IdentityFrame;

class ActivationService {
   public:
    static constexpr uint32_t kNonceForgetMs = comms::IdentityLink::kNonceForgetMs;

    ActivationService(ports::Identity& port, ports::Random& random, ports::Dfu& dfu,
                      identity::Variant variant)
        : port_(port), unit_(port, random), link_(unit_), dfu_(dfu), variant_(variant) {}

    void begin();
    void tick(uint32_t now_ms);

    Status challenge(const events::Peer& peer, uint32_t now_ms, ChallengeReply& out);
    Status verify_register(const events::Peer& peer, uint32_t now_ms,
                           const identity::Nonce& server_nonce,
                           const crypto::Ed25519::Signature& server_signature);
    Status complete_register(const events::Peer& peer, uint32_t now_ms, RegistrationReply& out);
    Status unlock(const events::Peer& peer, uint32_t now_ms, uint16_t serial,
                  const crypto::Ed25519::Signature& server_signature);
    bool live(const events::Peer& peer, uint32_t now_ms) const { return link_.live(peer, now_ms); }
    void forget(const events::Peer& peer) { link_.forget(peer); }
    void close_session() { link_.close(); }
    Status attest(const identity::Nonce& server_nonce, AttestationReply& out) const;
    Status identity(IdentityReply& out) const;

    bool activated() const { return link_.activated(); }
    std::optional<uint16_t> serial() const { return unit_.activation().serial; }
    settings::AirAddress address() const { return unit_.activation().address(); }
    static dfu::Product product() { return dfu::Product::Skypost; }
    identity::Variant variant() const { return variant_; }
    const identity::Unit& unit() const { return unit_; }
    const crypto::Ed25519::PublicKey& server_key() const { return port_.trusted_server_key(); }

   private:
    ports::Identity& port_;
    identity::Unit unit_;
    comms::IdentityLink link_;
    ports::Dfu& dfu_;
    identity::Variant variant_;
};

}

#endif
