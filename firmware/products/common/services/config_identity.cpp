#include <cstring>

#include "core/comms/identity_frames.h"
#include "core/dfu/update.h"
#include "core/util/cbor.h"
#include "products/common/services/config_service.h"

namespace skyblip::common {

bool ConfigService::running_version_text(char* out, size_t capacity) const {
    ports::ImageVersion running;
    if (dfu_ == nullptr || !dfu_->running_version(running)) return false;
    return dfu::format_version(running, out, capacity) > 0;
}

bool ConfigService::identity_refused_in_flight() {
    if (!identity_->activated() || !in_flight()) return false;
    refuse(link::Reason::InFlight);
    return true;
}

void ConfigService::challenge() {
    if (identity_refused_in_flight()) return;
    char version[dfu::kVersionTextBytes] = {0};
    if (!identity_->unit().key_provisioned() || !running_version_text(version, sizeof(version)) ||
        !identity_->open(channel_.claim().peer(), channel_.now_ms())) {
        refuse(link::Reason::Keyless);
        return;
    }
    const comms::ChallengeFrame fields{identity_->unit_nonce(), identity_->unit().server_key_id()};
    reply_cbor<comms::IdentityLink::kChallengeFrameBytes>(
        link::Command::Challenge,
        [&](cbor::Writer& writer) { comms::write_challenge(writer, fields); });
}

void ConfigService::register_unit(const cbor::Reader& frame) {
    if (identity_refused_in_flight()) return;
    char version[dfu::kVersionTextBytes] = {0};
    if (!identity_->unit().key_provisioned() || !running_version_text(version, sizeof(version))) {
        refuse(link::Reason::Keyless);
        return;
    }
    if (!identity_->live(channel_.claim().peer(), channel_.now_ms())) {
        refuse(link::Reason::NoSession);
        return;
    }
    if (channel_.payload_bytes_to(channel_.claim().holder()) <
        comms::IdentityLink::kRegistrationFrameBytes) {
        refuse_too_wide();
        return;
    }
    identity::Nonce server_nonce{};
    crypto::Ed25519::Signature signature{};
    if (!comms::decode_register(frame, server_nonce, signature) ||
        !identity_->unit().registers(identity_->unit_nonce(), server_nonce, signature)) {
        refuse(link::Reason::BadSignature);
        return;
    }
    identity_->hold_server_nonce(server_nonce);
    if (trusted_browser() || channel_.is_wired(channel_.claim().peer())) {
        send_registration();
        return;
    }
    stage(Pending::Register, link::Reason::ConfirmRegister);
}

void ConfigService::send_registration() {
    if (identity_ == nullptr ||
        !identity_->registering(channel_.claim().peer(), channel_.now_ms())) {
        refuse(link::Reason::NoSession);
        return;
    }
    identity::Unit& unit = identity_->unit();
    char version[dfu::kVersionTextBytes] = {0};
    if (!running_version_text(version, sizeof(version))) {
        refuse(link::Reason::Keyless);
        return;
    }
    const bool release = dfu_ != nullptr && dfu_->release_build();
    const std::optional<crypto::Ed25519::Signature> signature = unit.sign(
        identity::registration_message(
            unit.device_id(), unit.public_key(), identity_->unit_nonce(), identity_->server_nonce(),
            unit.server_key_id(), release, static_cast<uint8_t>(product_),
            static_cast<uint8_t>(variant_), unit.activation().bluetooth_tag, version)
            .bytes());
    if (!signature) {
        refuse(link::Reason::Keyless);
        return;
    }
    comms::RegistrationFrame fields{};
    fields.device_id = unit.device_id();
    fields.public_key = unit.public_key();
    std::memcpy(fields.version, version, sizeof(fields.version));
    fields.server_key_id = unit.server_key_id();
    fields.release = release;
    fields.signature = *signature;
    fields.product = product_;
    fields.variant = variant_;
    fields.bluetooth_tag = unit.activation().bluetooth_tag;
    reply_cbor<comms::IdentityLink::kRegistrationFrameBytes>(
        link::Command::Registration,
        [&](cbor::Writer& writer) { comms::write_registration(writer, fields); });
}

void ConfigService::attest(const cbor::Reader& frame) {
    if (identity_refused_in_flight()) return;
    identity::Unit& unit = identity_->unit();
    char version[dfu::kVersionTextBytes] = {0};
    if (!unit.key_provisioned() || !running_version_text(version, sizeof(version))) {
        refuse(link::Reason::Keyless);
        return;
    }
    if (channel_.payload_bytes_to(channel_.claim().holder()) <
        comms::IdentityLink::kAttestationFrameBytes) {
        refuse_too_wide();
        return;
    }
    identity::Nonce server_nonce{};
    if (!comms::decode_attest(frame, server_nonce)) {
        acknowledge(false, link::Reason::Invalid);
        return;
    }
    const bool release = dfu_ != nullptr && dfu_->release_build();
    const std::optional<crypto::Ed25519::Signature> signature =
        unit.sign(identity::attestation_message(unit.device_id(), unit.public_key(), server_nonce,
                                                release, static_cast<uint8_t>(product_),
                                                static_cast<uint8_t>(variant_), version)
                      .bytes());
    if (!signature) {
        refuse(link::Reason::Keyless);
        return;
    }
    comms::AttestationFrame fields{};
    fields.product = product_;
    fields.variant = variant_;
    std::memcpy(fields.version, version, sizeof(fields.version));
    fields.release = release;
    fields.device_id = unit.device_id();
    fields.signature = *signature;
    reply_cbor<comms::IdentityLink::kAttestationFrameBytes>(
        link::Command::Attestation,
        [&](cbor::Writer& writer) { comms::write_attestation(writer, fields); });
}

void ConfigService::unlock(const cbor::Reader& frame) {
    if (identity_refused_in_flight()) return;
    if (!identity_->live(channel_.claim().peer(), channel_.now_ms())) {
        refuse(link::Reason::NoSession);
        return;
    }
    if (!settings_writable()) {
        refuse(link::Reason::LowPower);
        return;
    }
    identity::UnlockCode code{};
    code.nonce = identity_->unit_nonce();
    identity_->close();
    if (!comms::decode_unlock(frame, code.serial, code.signature)) {
        refuse(link::Reason::BadSignature);
        return;
    }
    if (!identity_->unit().unlocks(code)) {
        refuse(link::Reason::BadSignature);
        return;
    }
    if (identity_->unit().activation().serial == code.serial) {
        acknowledge(true, link::Reason::Unlock);
        return;
    }
    identity_->hold_unlock(code);
    if (!identity_->activated()) settle_unlock();
}

void ConfigService::settle_unlock() {
    const std::optional<identity::UnlockCode> code = identity_->unlock_due();
    identity_->unlock_placed();
    if (!code) return;
    if (!settings_writable()) {
        refuse(link::Reason::LowPower);
        return;
    }
    if (identity_->unit().store(*code) != Status::Ok) {
        refuse(link::Reason::Flash);
        return;
    }
    acknowledge(true, link::Reason::Unlock);
}

}
