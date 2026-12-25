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
#include "core/util/span.h"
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

    Status challenge(uint32_t now_ms, ChallengeReply& out) {
        return challenge(kDirectPeer, now_ms, out);
    }
    Status challenge(const events::Peer& peer, uint32_t now_ms, ChallengeReply& out);
    Status verify_register(const events::Peer& peer, uint32_t now_ms,
                           const identity::Nonce& server_nonce,
                           const crypto::Ed25519::Signature& server_signature);
    Status complete_register(const events::Peer& peer, uint32_t now_ms, RegistrationReply& out);
    Status register_unit(uint32_t now_ms, const identity::Nonce& server_nonce,
                         const crypto::Ed25519::Signature& server_signature,
                         RegistrationReply& out) {
        return register_unit(kDirectPeer, now_ms, server_nonce, server_signature, out);
    }
    Status register_unit(const events::Peer& peer, uint32_t now_ms,
                         const identity::Nonce& server_nonce,
                         const crypto::Ed25519::Signature& server_signature,
                         RegistrationReply& out);
    Status unlock(uint32_t now_ms, uint16_t serial,
                  const crypto::Ed25519::Signature& server_signature) {
        return unlock(kDirectPeer, now_ms, serial, server_signature);
    }
    Status unlock(const events::Peer& peer, uint32_t now_ms, uint16_t serial,
                  const crypto::Ed25519::Signature& server_signature);
    bool live(const events::Peer& peer, uint32_t now_ms) const {
        return session_peer_ && *session_peer_ == peer && link_.live(peer, now_ms);
    }
    void forget(const events::Peer& peer);
    void close_session();
    Status attest(const identity::Nonce& server_nonce, AttestationReply& out) const;
    Status identity(IdentityReply& out) const;
    int handle_frame(ConstByteSpan request, uint32_t now_ms, bool may_write, ByteSpan reply);

    bool activated() const { return link_.activated(); }
    std::optional<uint16_t> serial() const { return unit_.activation().serial; }
    settings::AirAddress address() const { return unit_.activation().address(); }
    static dfu::Product product() { return dfu::Product::Skypost; }
    identity::Variant variant() const { return variant_; }
    const identity::Unit& unit() const { return unit_; }
    const crypto::Ed25519::PublicKey& server_key() const { return port_.trusted_server_key(); }

   private:
    static constexpr events::Peer kDirectPeer{0, 1};

    bool running_version_text(char* out, size_t capacity) const;
    int handle_challenge(uint32_t now_ms, ByteSpan reply);
    int handle_register(const cbor::Reader& frame, uint32_t now_ms, ByteSpan reply);
    int handle_unlock(const cbor::Reader& frame, uint32_t now_ms, bool may_write, ByteSpan reply);
    int handle_attest(const cbor::Reader& frame, ByteSpan reply) const;
    int handle_identity(ByteSpan reply) const;

    ports::Identity& port_;
    identity::Unit unit_;
    comms::IdentityLink link_;
    ports::Dfu& dfu_;
    identity::Variant variant_;
    std::optional<events::Peer> session_peer_{};
};

}

#endif
