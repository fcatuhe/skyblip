#include "products/skyblip_bravo/settings.h"

#include "core/comms/link_registry.h"
#include "core/settings/address.h"
#include "core/settings/blob.h"

namespace skyblip::bravo {

namespace {

constexpr size_t kPayload = sizeof(Settings);
static_assert(kPayload == 16, "a version 4 or 5 blob is read with this payload size");
static_assert(offsetof(Settings, power_switch) == 15,
              "version 5 puts power_switch in the padding after go_alarm");

template <class Value, class Assign>
Status apply_key(const Result<Value>& read, Assign assign) {
    if (read.status() == Status::NotFound) return Status::Ok;
    if (!read.ok()) return read.status();
    return assign(read.value());
}

}

Settings defaults() { return Settings{}; }

events::BluetoothAddress address_of(const PeerPin& pin) {
    events::BluetoothAddress address{};
    address.type = pin.address_type;
    for (size_t i = 0; i < kPeerAddressBytes; i++) address.bytes[i] = pin.address[i];
    return address;
}

PeerPin pin_of(const events::BluetoothAddress& address) {
    PeerPin pin{};
    pin.address_type = address.type;
    for (size_t i = 0; i < kPeerAddressBytes; i++) pin.address[i] = address.bytes[i];
    pin.pinned = true;
    return pin;
}

Status validate(const Settings& settings) {
    if (settings.alarm > Alarm::Loud || settings.go_alarm > Alarm::Loud) return Status::OutOfRange;
    if (settings.aircraft_address > settings::kAddressMask) return Status::OutOfRange;
    if (settings.power_switch > power::Switch::Cable) return Status::OutOfRange;
    return Status::Ok;
}

size_t blob_size() { return settings::blob_bytes(kPayload); }

void to_blob(const Settings& settings, uint8_t* out, size_t capacity) {
    settings::seal(kBlobVersion, &settings, kPayload, out, capacity);
}

Status from_blob(const uint8_t* in, size_t length, Settings& out) {
    if (length < settings::kBlobOverhead) return Status::Crc;
    const uint8_t version = settings::blob_version(in);
    if (version != kBlobVersion && version != kBlobVersionBeforePowerSwitch)
        return Status::Unsupported;
    Settings read{};
    const Status status = settings::open(in, length, kPayload, &read);
    if (status != Status::Ok) return status;
    if (version == kBlobVersionBeforePowerSwitch) read.power_switch = power::Switch::Button;
    if (validate(read) != Status::Ok) return Status::Invalid;
    out = read;
    return Status::Ok;
}

void write_settings_fields(cbor::Writer& writer, const Settings& settings) {
    writer.add_unsigned(link::config_key::kAircraftAddress, settings.aircraft_address);
    writer.add_code(link::config_key::kAlarm, alarm_in_force(settings));
}

void write_config_fields(cbor::Writer& writer, const Settings& settings) {
    write_settings_fields(writer, settings);
    writer.add_boolean(link::config_key::kAlarmFromGo, settings.peer.pinned);
}

Status apply_settings(Settings& settings, const cbor::Reader& frame) {
    Settings next = settings;
    Status status = apply_key(frame.read_unsigned(link::set_key::kAlarm), [&](uint32_t value) {
        if (value > static_cast<uint32_t>(Alarm::Loud)) return Status::OutOfRange;
        if (settings.peer.pinned) return Status::Unsupported;
        next.alarm = static_cast<Alarm>(value);
        return Status::Ok;
    });
    if (status == Status::Ok)
        status =
            apply_key(frame.read_unsigned(link::set_key::kAircraftAddress), [&](uint32_t value) {
                if (value > settings::kAddressMask) return Status::OutOfRange;
                next.aircraft_address = value;
                next.aircraft_address_from_go = false;
                return Status::Ok;
            });
    if (status == Status::Ok)
        status = apply_key(frame.read_unsigned(link::set_key::kPowerSwitch), [&](uint32_t value) {
            if (value > static_cast<uint32_t>(power::Switch::Cable)) return Status::OutOfRange;
            next.power_switch = static_cast<power::Switch>(value);
            return Status::Ok;
        });
    if (status == Status::Ok) status = validate(next);
    if (status != Status::Ok) return status;
    settings = next;
    return Status::Ok;
}

}
