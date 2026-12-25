#include "products/skypost/services/activation.h"

#include <cstring>

namespace skyblip::skypost {

void ActivationService::begin() {
    unit_.load();
    session_open_ = false;
}

void ActivationService::tick(uint32_t now_ms) {
    if (session_open_ && now_ms - opened_ms_ >= kNonceForgetMs) session_open_ = false;
}

Status ActivationService::challenge(uint32_t now_ms, ChallengeReply& out) {
    out = ChallengeReply{};
    session_open_ = false;
    char version[dfu::kVersionTextBytes]{};
    if (!unit_.key_provisioned() || !running_version_text(version, sizeof(version)) ||
        !unit_.draw_nonce(unit_nonce_))
        return Status::Down;
    opened_ms_ = now_ms;
    session_open_ = true;
    out.unit_nonce = unit_nonce_;
    out.server_key_id = unit_.server_key_id();
    return Status::Ok;
}

Status ActivationService::register_unit(uint32_t now_ms, const identity::Nonce& server_nonce,
                                        const crypto::Ed25519::Signature& server_signature,
                                        RegistrationReply& out) {
    out = RegistrationReply{};
    if (!session_open_) return Status::Invalid;
    if (!live(now_ms)) {
        session_open_ = false;
        return Status::Timeout;
    }
    char version[dfu::kVersionTextBytes]{};
    if (!unit_.key_provisioned() || !running_version_text(version, sizeof(version)))
        return Status::Down;
    if (!unit_.registers(unit_nonce_, server_nonce, server_signature)) return Status::Mismatch;

    const bool release = dfu_.release_build();
    const std::optional<crypto::Ed25519::Signature> signature =
        unit_.sign(identity::registration_message(
                       unit_.device_id(), unit_.public_key(), unit_nonce_, server_nonce,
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

Status ActivationService::unlock(uint32_t now_ms, uint16_t serial,
                                 const crypto::Ed25519::Signature& server_signature) {
    if (!session_open_) return Status::Invalid;
    const bool still_live = live(now_ms);
    const identity::Nonce nonce = unit_nonce_;
    session_open_ = false;
    if (!still_live) return Status::Timeout;

    identity::UnlockCode code{};
    code.serial = serial;
    code.nonce = nonce;
    code.signature = server_signature;
    if (!unit_.unlocks(code)) return Status::Mismatch;
    if (unit_.activation().serial == serial) return Status::Ok;
    return unit_.store(code);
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

bool ActivationService::live(uint32_t now_ms) const {
    return session_open_ && now_ms - opened_ms_ < kNonceForgetMs;
}

bool ActivationService::running_version_text(char* out, size_t capacity) const {
    ports::ImageVersion running{};
    if (!dfu_.running_version(running)) return false;
    return dfu::format_version(running, out, capacity) > 0;
}

}
