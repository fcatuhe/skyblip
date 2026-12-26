#include "products/skypost/services/activation.h"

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
    comms::FirmwareIdentity firmware{};
    if (!unit_.key_provisioned() ||
        !comms::read_firmware_identity(&dfu_, product(), variant_, firmware) ||
        !link_.open(peer, now_ms))
        return Status::Down;
    out.unit_nonce = link_.unit_nonce();
    out.server_key_id = unit_.server_key_id();
    return Status::Ok;
}

Status ActivationService::verify_register(const events::Peer& peer, uint32_t now_ms,
                                          const identity::Nonce& server_nonce,
                                          const crypto::Ed25519::Signature& server_signature) {
    if (!link_.has_session()) return Status::Invalid;
    if (!link_.live(peer, now_ms)) {
        close_session();
        return Status::Timeout;
    }
    comms::FirmwareIdentity firmware{};
    if (!unit_.key_provisioned() ||
        !comms::read_firmware_identity(&dfu_, product(), variant_, firmware))
        return Status::Down;
    if (!unit_.registers(link_.unit_nonce(), server_nonce, server_signature))
        return Status::Mismatch;
    link_.hold_server_nonce(server_nonce);
    return Status::Ok;
}

Status ActivationService::complete_register(const events::Peer& peer, uint32_t now_ms,
                                            RegistrationReply& out) {
    out = RegistrationReply{};
    if (!link_.registering(peer, now_ms)) {
        close_session();
        return Status::Timeout;
    }
    comms::FirmwareIdentity firmware{};
    if (!unit_.key_provisioned() ||
        !comms::read_firmware_identity(&dfu_, product(), variant_, firmware) ||
        !comms::make_registration_frame(unit_, link_.unit_nonce(), link_.server_nonce(), firmware,
                                        out))
        return Status::Down;
    return Status::Ok;
}

Status ActivationService::unlock(const events::Peer& peer, uint32_t now_ms, uint16_t serial,
                                 const crypto::Ed25519::Signature& server_signature) {
    if (!link_.has_session()) return Status::Invalid;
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

Status ActivationService::attest(const identity::Nonce& server_nonce, AttestationReply& out) const {
    out = AttestationReply{};
    comms::FirmwareIdentity firmware{};
    if (!unit_.key_provisioned() ||
        !comms::read_firmware_identity(&dfu_, product(), variant_, firmware) ||
        !comms::make_attestation_frame(unit_, server_nonce, firmware, out))
        return Status::Down;
    return Status::Ok;
}

namespace {

constexpr uint32_t capability_bit(link::Capability capability) {
    return uint32_t{1} << static_cast<uint8_t>(capability);
}

constexpr uint32_t kStationCapabilities =
    capability_bit(link::Capability::StationStatus) | capability_bit(link::Capability::WifiUpdate);

}

Status ActivationService::identity(IdentityReply& out) const {
    out = IdentityReply{};
    comms::FirmwareIdentity firmware{};
    if (!comms::read_firmware_identity(&dfu_, product(), variant_, firmware)) return Status::Down;
    comms::make_identity_frame(unit_, firmware, true, out, kStationCapabilities);
    return Status::Ok;
}

}
