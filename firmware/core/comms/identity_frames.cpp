#include "core/comms/identity_frames.h"

#include <array>

#include "core/identity/unlock_code.h"

namespace skyblip::comms {

namespace {

constexpr uint32_t kSerialCeiling = 0xFFFF;

template <size_t Width, size_t Bytes>
bool read_bytes(const cbor::Reader& frame, uint32_t key, std::array<uint8_t, Bytes>& out) {
    static_assert(Width == Bytes, "the registry fixes the width the identity type holds");
    return frame.read_bytes(key, ByteSpan(out.data(), Bytes)) == Status::Ok;
}

template <size_t Width, size_t Bytes>
void add_bytes(cbor::Writer& writer, uint32_t key, const std::array<uint8_t, Bytes>& bytes) {
    static_assert(Width == Bytes, "the registry fixes the width the identity type holds");
    writer.add_bytes(key, ConstByteSpan(bytes.data(), Bytes));
}

template <class Body>
int encode(link::Command command, uint8_t* out, int capacity, Body&& write_body) {
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, command);
    write_body(writer);
    return writer.finish();
}

}

void write_challenge(cbor::Writer& writer, const ChallengeFrame& fields) {
    add_bytes<link::challenge_bytes::kNonce>(writer, link::challenge_key::kNonce,
                                             fields.unit_nonce);
    add_bytes<link::challenge_bytes::kServerKeyId>(writer, link::challenge_key::kServerKeyId,
                                                   fields.server_key_id);
}

void write_registration(cbor::Writer& writer, const RegistrationFrame& fields) {
    add_bytes<link::registration_bytes::kDeviceId>(writer, link::registration_key::kDeviceId,
                                                   fields.device_id);
    add_bytes<link::registration_bytes::kPublicKey>(writer, link::registration_key::kPublicKey,
                                                    fields.public_key);
    writer.add_text(link::registration_key::kVersion, fields.version);
    add_bytes<link::registration_bytes::kServerKeyId>(writer, link::registration_key::kServerKeyId,
                                                      fields.server_key_id);
    writer.add_boolean(link::registration_key::kRelease, fields.release);
    add_bytes<link::registration_bytes::kSignature>(writer, link::registration_key::kSignature,
                                                    fields.signature);
    writer.add_code(link::registration_key::kProduct, fields.product);
    writer.add_code(link::registration_key::kVariant, fields.variant);
    writer.add_unsigned(link::registration_key::kBluetoothTag, fields.bluetooth_tag);
}

void write_attestation(cbor::Writer& writer, const AttestationFrame& fields) {
    writer.add_code(link::attestation_key::kProduct, fields.product);
    writer.add_code(link::attestation_key::kVariant, fields.variant);
    writer.add_text(link::attestation_key::kVersion, fields.version);
    writer.add_boolean(link::attestation_key::kRelease, fields.release);
    add_bytes<link::attestation_bytes::kDeviceId>(writer, link::attestation_key::kDeviceId,
                                                  fields.device_id);
    add_bytes<link::attestation_bytes::kSignature>(writer, link::attestation_key::kSignature,
                                                   fields.signature);
}

void write_identity(cbor::Writer& writer, const IdentityFrame& fields) {
    writer.add_code(link::identity_key::kProduct, fields.product);
    writer.add_code(link::identity_key::kVariant, fields.variant);
    writer.add_text(link::identity_key::kVersion, fields.version);
    writer.add_boolean(link::identity_key::kRelease, fields.release);
    add_bytes<link::identity_bytes::kDeviceId>(writer, link::identity_key::kDeviceId,
                                               fields.device_id);
    writer.add_unsigned(link::identity_key::kBluetoothTag, fields.bluetooth_tag);
    if (fields.usb_link) writer.add_boolean(link::identity_key::kUsbLink, true);
}

int encode_challenge(const ChallengeFrame& fields, uint8_t* out, int capacity) {
    return encode(link::Command::Challenge, out, capacity,
                  [&](cbor::Writer& writer) { write_challenge(writer, fields); });
}

int encode_registration(const RegistrationFrame& fields, uint8_t* out, int capacity) {
    return encode(link::Command::Registration, out, capacity,
                  [&](cbor::Writer& writer) { write_registration(writer, fields); });
}

int encode_attestation(const AttestationFrame& fields, uint8_t* out, int capacity) {
    return encode(link::Command::Attestation, out, capacity,
                  [&](cbor::Writer& writer) { write_attestation(writer, fields); });
}

int encode_identity(const IdentityFrame& fields, uint8_t* out, int capacity) {
    return encode(link::Command::Identity, out, capacity,
                  [&](cbor::Writer& writer) { write_identity(writer, fields); });
}

int encode_acknowledgement(bool ok, link::Reason reason, uint8_t* out, int capacity) {
    return encode(link::Command::Acknowledgement, out, capacity, [&](cbor::Writer& writer) {
        writer.add_boolean(link::acknowledgement_key::kAcknowledge, ok);
        writer.add_code(link::acknowledgement_key::kReason, reason);
    });
}

bool decode_register(const cbor::Reader& frame, identity::Nonce& server_nonce,
                     crypto::Ed25519::Signature& signature) {
    return read_bytes<link::register_bytes::kServerNonce>(frame, link::register_key::kServerNonce,
                                                          server_nonce) &&
           read_bytes<link::register_bytes::kSignature>(frame, link::register_key::kSignature,
                                                        signature);
}

bool decode_unlock(const cbor::Reader& frame, uint16_t& serial,
                   crypto::Ed25519::Signature& signature) {
    const Result<uint32_t> read = frame.read_unsigned(link::unlock_key::kSerial);
    if (!read.ok() || read.value() < identity::kFirstSerial || read.value() > kSerialCeiling ||
        !read_bytes<link::unlock_bytes::kSignature>(frame, link::unlock_key::kSignature, signature))
        return false;
    serial = static_cast<uint16_t>(read.value());
    return true;
}

bool decode_attest(const cbor::Reader& frame, identity::Nonce& server_nonce) {
    return read_bytes<link::attest_bytes::kServerNonce>(frame, link::attest_key::kServerNonce,
                                                        server_nonce);
}

}
