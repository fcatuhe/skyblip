#ifndef SKYBLIP_CORE_COMMS_IDENTITY_FRAMES_H
#define SKYBLIP_CORE_COMMS_IDENTITY_FRAMES_H

#include <cstdint>
#include <optional>

#include "core/comms/link_registry.h"
#include "core/crypto/ed25519.h"
#include "core/dfu/update.h"
#include "core/identity/messages.h"
#include "core/identity/unit.h"
#include "core/identity/variant.h"
#include "core/util/cbor.h"
#include "ports/dfu.h"

namespace skyblip::comms {

struct ChallengeFrame {
    identity::Nonce unit_nonce{};
    identity::ServerKeyId server_key_id{};
};

struct RegistrationFrame {
    identity::DeviceId device_id{};
    crypto::Ed25519::PublicKey public_key{};
    char version[dfu::kVersionTextBytes]{};
    identity::ServerKeyId server_key_id{};
    bool release{false};
    crypto::Ed25519::Signature signature{};
    dfu::Product product{dfu::Product::Go};
    identity::Variant variant{identity::Variant::Standard};
    uint16_t bluetooth_tag{0};
};

struct AttestationFrame {
    dfu::Product product{dfu::Product::Go};
    identity::Variant variant{identity::Variant::Standard};
    char version[dfu::kVersionTextBytes]{};
    bool release{false};
    identity::DeviceId device_id{};
    crypto::Ed25519::Signature signature{};
};

struct IdentityFrame {
    dfu::Product product{dfu::Product::Go};
    identity::Variant variant{identity::Variant::Standard};
    char version[dfu::kVersionTextBytes]{};
    bool release{false};
    identity::DeviceId device_id{};
    uint16_t bluetooth_tag{0};
    bool usb_link{false};
    std::optional<uint32_t> capabilities{};
};

struct FirmwareIdentity {
    dfu::Product product{dfu::Product::Go};
    identity::Variant variant{identity::Variant::Standard};
    char version[dfu::kVersionTextBytes]{};
    bool release{false};
};

bool read_firmware_identity(ports::Dfu* dfu, dfu::Product product, identity::Variant variant,
                            FirmwareIdentity& out);
bool make_registration_frame(const identity::Unit& unit, const identity::Nonce& unit_nonce,
                             const identity::Nonce& server_nonce, const FirmwareIdentity& firmware,
                             RegistrationFrame& out);
bool make_attestation_frame(const identity::Unit& unit, const identity::Nonce& server_nonce,
                            const FirmwareIdentity& firmware, AttestationFrame& out);
void make_identity_frame(const identity::Unit& unit, const FirmwareIdentity& firmware,
                         bool usb_link, IdentityFrame& out,
                         std::optional<uint32_t> capabilities = std::nullopt);

void write_challenge(cbor::Writer& writer, const ChallengeFrame& fields);
void write_registration(cbor::Writer& writer, const RegistrationFrame& fields);
void write_attestation(cbor::Writer& writer, const AttestationFrame& fields);
void write_identity(cbor::Writer& writer, const IdentityFrame& fields);

int encode_challenge(const ChallengeFrame& fields, uint8_t* out, int capacity);
int encode_registration(const RegistrationFrame& fields, uint8_t* out, int capacity);
int encode_attestation(const AttestationFrame& fields, uint8_t* out, int capacity);
int encode_identity(const IdentityFrame& fields, uint8_t* out, int capacity);
int encode_acknowledgement(bool ok, link::Reason reason, uint8_t* out, int capacity);

bool decode_register(const cbor::Reader& frame, identity::Nonce& server_nonce,
                     crypto::Ed25519::Signature& signature);
bool decode_unlock(const cbor::Reader& frame, uint16_t& serial,
                   crypto::Ed25519::Signature& signature);
bool decode_attest(const cbor::Reader& frame, identity::Nonce& server_nonce);

}

#endif
