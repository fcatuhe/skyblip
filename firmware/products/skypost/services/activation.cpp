#include "products/skypost/services/activation.h"

#include <cstring>

namespace skyblip::skypost {

void ActivationService::begin() {
    unit_.load();
    close_session();
}

void ActivationService::tick(uint32_t now_ms) { link_.tick(now_ms); }

Status ActivationService::challenge(const events::Peer& peer, uint32_t now_ms,
                                    ChallengeReply& out) {
    out = ChallengeReply{};
    close_session();
    char version[dfu::kVersionTextBytes]{};
    if (!unit_.key_provisioned() || !running_version_text(version, sizeof(version)) ||
        !link_.open(peer, now_ms))
        return Status::Down;
    session_peer_ = peer;
    out.unit_nonce = link_.unit_nonce();
    out.server_key_id = unit_.server_key_id();
    return Status::Ok;
}

Status ActivationService::verify_register(const events::Peer& peer, uint32_t now_ms,
                                          const identity::Nonce& server_nonce,
                                          const crypto::Ed25519::Signature& server_signature) {
    if (!session_peer_) return Status::Invalid;
    if (!link_.live(peer, now_ms)) {
        close_session();
        return Status::Timeout;
    }
    char version[dfu::kVersionTextBytes]{};
    if (!unit_.key_provisioned() || !running_version_text(version, sizeof(version)))
        return Status::Down;
    if (!unit_.registers(link_.unit_nonce(), server_nonce, server_signature))
        return Status::Mismatch;
    link_.hold_server_nonce(server_nonce);
    return Status::Ok;
}

Status ActivationService::complete_register(const events::Peer& peer, uint32_t now_ms,
                                            RegistrationReply& out) {
    out = RegistrationReply{};
    if (!session_peer_ || !link_.registering(peer, now_ms)) {
        close_session();
        return Status::Timeout;
    }
    char version[dfu::kVersionTextBytes]{};
    if (!unit_.key_provisioned() || !running_version_text(version, sizeof(version)))
        return Status::Down;
    const bool release = dfu_.release_build();
    const std::optional<crypto::Ed25519::Signature> signature = unit_.sign(
        identity::registration_message(
            unit_.device_id(), unit_.public_key(), link_.unit_nonce(), link_.server_nonce(),
            unit_.server_key_id(), release, static_cast<uint8_t>(product()),
            static_cast<uint8_t>(variant_), unit_.activation().bluetooth_tag, version)
            .bytes());
    if (!signature) return Status::Down;

    out.device_id = unit_.device_id();
    out.public_key = unit_.public_key();
    std::memcpy(out.version, version, sizeof(out.version));
    out.server_key_id = unit_.server_key_id();
    out.release = release;
    out.product = product();
    out.variant = variant_;
    out.bluetooth_tag = unit_.activation().bluetooth_tag;
    out.signature = *signature;
    return Status::Ok;
}

Status ActivationService::register_unit(const events::Peer& peer, uint32_t now_ms,
                                        const identity::Nonce& server_nonce,
                                        const crypto::Ed25519::Signature& server_signature,
                                        RegistrationReply& out) {
    out = RegistrationReply{};
    const Status verified = verify_register(peer, now_ms, server_nonce, server_signature);
    if (!is_ok(verified)) return verified;
    return complete_register(peer, now_ms, out);
}

Status ActivationService::unlock(const events::Peer& peer, uint32_t now_ms, uint16_t serial,
                                 const crypto::Ed25519::Signature& server_signature) {
    if (!session_peer_) return Status::Invalid;
    const bool still_live = link_.live(peer, now_ms);
    const identity::Nonce nonce = link_.unit_nonce();
    close_session();
    if (!still_live) return Status::Timeout;

    identity::UnlockCode code{};
    code.serial = serial;
    code.nonce = nonce;
    code.signature = server_signature;
    if (!unit_.unlocks(code)) return Status::Mismatch;
    if (unit_.activation().serial == serial) return Status::Ok;
    return unit_.store(code);
}

void ActivationService::forget(const events::Peer& peer) {
    link_.forget(peer);
    if (session_peer_ && *session_peer_ == peer) session_peer_.reset();
}

void ActivationService::close_session() {
    link_.close();
    session_peer_.reset();
}

Status ActivationService::attest(const identity::Nonce& server_nonce, AttestationReply& out) const {
    out = AttestationReply{};
    char version[dfu::kVersionTextBytes]{};
    if (!unit_.key_provisioned() || !running_version_text(version, sizeof(version)))
        return Status::Down;
    const bool release = dfu_.release_build();
    const std::optional<crypto::Ed25519::Signature> signature =
        unit_.sign(identity::attestation_message(
                       unit_.device_id(), unit_.public_key(), server_nonce, release,
                       static_cast<uint8_t>(product()), static_cast<uint8_t>(variant_), version)
                       .bytes());
    if (!signature) return Status::Down;

    out.product = product();
    out.variant = variant_;
    std::memcpy(out.version, version, sizeof(out.version));
    out.release = release;
    out.device_id = unit_.device_id();
    out.signature = *signature;
    return Status::Ok;
}

Status ActivationService::identity(IdentityReply& out) const {
    out = IdentityReply{};
    char version[dfu::kVersionTextBytes]{};
    if (!running_version_text(version, sizeof(version))) return Status::Down;
    out.product = product();
    out.variant = variant_;
    std::memcpy(out.version, version, sizeof(out.version));
    out.release = dfu_.release_build();
    out.device_id = unit_.device_id();
    out.bluetooth_tag = unit_.activation().bluetooth_tag;
    out.usb_link = true;
    return Status::Ok;
}

int ActivationService::handle_frame(ConstByteSpan request, uint32_t now_ms, bool may_write,
                                    ByteSpan reply) {
    const int capacity = static_cast<int>(reply.size());
    const cbor::Reader frame(request);
    if (!frame.valid())
        return comms::encode_acknowledgement(false, link::Reason::Invalid, reply.data(), capacity);
    const Result<uint32_t> command = frame.read_unsigned(link::kCommandKey);
    if (!command.ok())
        return comms::encode_acknowledgement(false, link::Reason::NoCommand, reply.data(),
                                             capacity);

    if (command.value() > UINT8_MAX)
        return comms::encode_acknowledgement(false, link::Reason::UnknownCommand, reply.data(),
                                             capacity);
    const auto cmd = static_cast<link::Command>(command.value());
    const bool known = cmd == link::Command::Challenge || cmd == link::Command::Register ||
                       cmd == link::Command::Unlock || cmd == link::Command::Attest ||
                       cmd == link::Command::Identity;
    if (!known)
        return comms::encode_acknowledgement(false, link::Reason::UnknownCommand, reply.data(),
                                             capacity);
    if (!frame.keys_within(link::host_keys(cmd)))
        return comms::encode_acknowledgement(false, link::Reason::Invalid, reply.data(), capacity);

    switch (cmd) {
        case link::Command::Challenge: return handle_challenge(now_ms, reply);
        case link::Command::Register: return handle_register(frame, now_ms, reply);
        case link::Command::Unlock: return handle_unlock(frame, now_ms, may_write, reply);
        case link::Command::Attest: return handle_attest(frame, reply);
        case link::Command::Identity: return handle_identity(reply);
        default:
            return comms::encode_acknowledgement(false, link::Reason::UnknownCommand, reply.data(),
                                                 capacity);
    }
}

int ActivationService::handle_challenge(uint32_t now_ms, ByteSpan reply) {
    const int capacity = static_cast<int>(reply.size());
    ChallengeReply fields{};
    if (!is_ok(challenge(now_ms, fields)))
        return comms::encode_acknowledgement(false, link::Reason::Keyless, reply.data(), capacity);
    return comms::encode_challenge(fields, reply.data(), capacity);
}

int ActivationService::handle_register(const cbor::Reader& frame, uint32_t now_ms, ByteSpan reply) {
    const int capacity = static_cast<int>(reply.size());
    identity::Nonce server_nonce{};
    crypto::Ed25519::Signature signature{};
    if (!comms::decode_register(frame, server_nonce, signature))
        return comms::encode_acknowledgement(false, link::Reason::BadSignature, reply.data(),
                                             capacity);
    RegistrationReply fields{};
    const Status status = register_unit(now_ms, server_nonce, signature, fields);
    if (is_ok(status)) return comms::encode_registration(fields, reply.data(), capacity);
    const link::Reason reason =
        status == Status::Down
            ? link::Reason::Keyless
            : (status == Status::Mismatch ? link::Reason::BadSignature : link::Reason::NoSession);
    return comms::encode_acknowledgement(false, reason, reply.data(), capacity);
}

int ActivationService::handle_unlock(const cbor::Reader& frame, uint32_t now_ms, bool may_write,
                                     ByteSpan reply) {
    const int capacity = static_cast<int>(reply.size());
    if (!live(kDirectPeer, now_ms)) {
        close_session();
        return comms::encode_acknowledgement(false, link::Reason::NoSession, reply.data(),
                                             capacity);
    }
    if (!may_write)
        return comms::encode_acknowledgement(false, link::Reason::LowPower, reply.data(), capacity);
    uint16_t serial = 0;
    crypto::Ed25519::Signature signature{};
    if (!comms::decode_unlock(frame, serial, signature)) {
        close_session();
        return comms::encode_acknowledgement(false, link::Reason::BadSignature, reply.data(),
                                             capacity);
    }
    const Status status = unlock(now_ms, serial, signature);
    if (is_ok(status))
        return comms::encode_acknowledgement(true, link::Reason::Unlock, reply.data(), capacity);
    const link::Reason reason =
        status == Status::Mismatch ? link::Reason::BadSignature : link::Reason::Flash;
    return comms::encode_acknowledgement(false, reason, reply.data(), capacity);
}

int ActivationService::handle_attest(const cbor::Reader& frame, ByteSpan reply) const {
    const int capacity = static_cast<int>(reply.size());
    identity::Nonce server_nonce{};
    if (!comms::decode_attest(frame, server_nonce))
        return comms::encode_acknowledgement(false, link::Reason::Invalid, reply.data(), capacity);
    AttestationReply fields{};
    if (!is_ok(attest(server_nonce, fields)))
        return comms::encode_acknowledgement(false, link::Reason::Keyless, reply.data(), capacity);
    return comms::encode_attestation(fields, reply.data(), capacity);
}

int ActivationService::handle_identity(ByteSpan reply) const {
    const int capacity = static_cast<int>(reply.size());
    IdentityReply fields{};
    if (!is_ok(identity(fields)))
        return comms::encode_acknowledgement(false, link::Reason::NoVersion, reply.data(),
                                             capacity);
    return comms::encode_identity(fields, reply.data(), capacity);
}

bool ActivationService::running_version_text(char* out, size_t capacity) const {
    ports::ImageVersion running{};
    if (!dfu_.running_version(running)) return false;
    return dfu::format_version(running, out, capacity) > 0;
}

}
