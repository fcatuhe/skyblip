#include "products/skypost/settings.h"

#include <algorithm>
#include <cstring>

#include "core/settings/address.h"
#include "core/util/format.h"
#include "protocols/common/little_endian.h"

namespace skyblip::skypost {

namespace {

constexpr size_t kShortestPassphraseBytes = 8;
constexpr int16_t kAntennaGainFloorCentiDbd = -1000;
constexpr int16_t kAntennaGainCeilingCentiDbd = 1500;
constexpr int16_t kCableLossCeilingCentiDb = 1000;
constexpr uint8_t kSlugHexDigits = 6;
constexpr uint8_t kBlobMagic[4] = {'S', 'K', 'P', 'S'};
constexpr uint8_t kLegacyTestOgnBlobVersion = 1;
constexpr uint8_t kBlobVersion = 2;
constexpr uint16_t kLegacyTestOgnPort = 15580;
constexpr uint16_t kLiveOgnPort = 14580;
constexpr size_t kBlobHeaderBytes = 16;
static_assert(kBlobHeaderBytes + sizeof(Settings::wifi_ssid) + sizeof(Settings::wifi_passphrase) +
                      sizeof(Settings::station_name) + sizeof(Settings::ogn_host) +
                      sizeof(Settings::adsbfi_host) ==
                  kSettingsBlobBytes,
              "settings blob size matches its fields");

template <size_t Capacity>
void copy_text(uint8_t*& cursor, const char (&text)[Capacity]) {
    std::memcpy(cursor, text, Capacity);
    cursor += Capacity;
}

template <size_t Capacity>
void read_text(const uint8_t*& cursor, char (&text)[Capacity]) {
    std::memcpy(text, cursor, Capacity);
    cursor += Capacity;
}

template <size_t Capacity>
size_t text_bytes(const char (&text)[Capacity]) {
    return static_cast<size_t>(std::find(text, text + Capacity, '\0') - text);
}

template <size_t Capacity>
bool terminated(const char (&text)[Capacity]) {
    return text_bytes(text) < Capacity;
}

template <size_t Capacity>
bool valid_endpoint(const char (&host)[Capacity], uint16_t port) {
    const bool spaced = std::any_of(host, host + text_bytes(host),
                                    [](char c) { return c <= ' ' || c == '/' || c == 0x7F; });
    return terminated(host) && host[0] != '\0' && !spaced && port != 0;
}

template <size_t Capacity>
bool read_optional_text(const cbor::Reader& frame, uint32_t key, char (&out)[Capacity],
                        bool& present, link::Reason& refusal) {
    char buffer[Capacity]{};
    const Status status = frame.read_text(key, buffer, static_cast<int>(Capacity));
    if (status == Status::NotFound) {
        present = false;
        return true;
    }
    if (!is_ok(status)) {
        refusal = status == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
        return false;
    }
    std::memcpy(out, buffer, Capacity);
    present = true;
    return true;
}

bool read_optional_u16(const cbor::Reader& frame, uint32_t key, uint16_t& out,
                       link::Reason& refusal) {
    const Result<uint32_t> value = frame.read_unsigned(key);
    if (value.status() == Status::NotFound) return true;
    if (!value.ok()) {
        refusal =
            value.status() == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
        return false;
    }
    if (value.value() > UINT16_MAX) {
        refusal = link::Reason::OutOfRange;
        return false;
    }
    out = static_cast<uint16_t>(value.value());
    return true;
}

bool read_optional_i16(const cbor::Reader& frame, uint32_t key, int16_t& out,
                       link::Reason& refusal) {
    const Result<int32_t> value = frame.read_integer(key);
    if (value.status() == Status::NotFound) return true;
    if (!value.ok()) {
        refusal =
            value.status() == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
        return false;
    }
    if (value.value() < INT16_MIN || value.value() > INT16_MAX) {
        refusal = link::Reason::OutOfRange;
        return false;
    }
    out = static_cast<int16_t>(value.value());
    return true;
}

}

size_t station_slug(std::optional<uint16_t> serial, char* out, size_t cap) {
    if (!serial || *serial == 0 || cap < kStationSlugBytes) {
        if (cap > 0) out[0] = '\0';
        return 0;
    }
    int written = format_string(out, "post-");
    written += format_hex(out + written, settings::address_of(*serial), kSlugHexDigits);
    out[written] = '\0';
    std::transform(out, out + written, out, [](char c) {
        return c >= 'A' && c <= 'F' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return static_cast<size_t>(written);
}

bool valid_wifi(const Settings& settings) {
    if (!terminated(settings.wifi_ssid) || !terminated(settings.wifi_passphrase)) return false;
    const size_t passphrase_bytes = text_bytes(settings.wifi_passphrase);
    if (settings.wifi_ssid[0] == '\0') return passphrase_bytes == 0;
    return passphrase_bytes == 0 || passphrase_bytes >= kShortestPassphraseBytes;
}

bool valid_feeds(const Settings& settings) {
    return settings.feed_source <= FeedSource::Both &&
           valid_endpoint(settings.ogn_host, settings.ogn_port) &&
           valid_endpoint(settings.adsbfi_host, settings.adsbfi_port);
}

bool valid_antenna(const Settings& settings) {
    return settings.antenna_gain_centi_dbd >= kAntennaGainFloorCentiDbd &&
           settings.antenna_gain_centi_dbd <= kAntennaGainCeilingCentiDbd &&
           settings.cable_loss_centi_db >= 0 &&
           settings.cable_loss_centi_db <= kCableLossCeilingCentiDb;
}

bool valid(const Settings& settings) {
    return valid_wifi(settings) && valid_feeds(settings) && valid_antenna(settings) &&
           terminated(settings.station_name) && settings.relay_mode <= uplink::RelayMode::Wide;
}

size_t to_blob(const Settings& settings, uint8_t* out, size_t capacity) {
    if (out == nullptr || capacity < kSettingsBlobBytes || !valid(settings)) return 0;
    uint8_t* cursor = out;
    std::memcpy(cursor, kBlobMagic, sizeof(kBlobMagic));
    cursor += sizeof(kBlobMagic);
    *cursor++ = kBlobVersion;
    *cursor++ = static_cast<uint8_t>(settings.relay_mode);
    *cursor++ = static_cast<uint8_t>(settings.feed_source);
    *cursor++ = 0;
    wire::put_uint16(cursor, settings.ogn_port);
    cursor += 2;
    wire::put_uint16(cursor, settings.adsbfi_port);
    cursor += 2;
    wire::put_uint16(cursor, static_cast<uint16_t>(settings.antenna_gain_centi_dbd));
    cursor += 2;
    wire::put_uint16(cursor, static_cast<uint16_t>(settings.cable_loss_centi_db));
    cursor += 2;
    copy_text(cursor, settings.wifi_ssid);
    copy_text(cursor, settings.wifi_passphrase);
    copy_text(cursor, settings.station_name);
    copy_text(cursor, settings.ogn_host);
    copy_text(cursor, settings.adsbfi_host);
    return static_cast<size_t>(cursor - out);
}

bool from_blob(const uint8_t* data, size_t bytes, Settings& out) {
    if (data == nullptr || bytes != kSettingsBlobBytes) return false;
    if (std::memcmp(data, kBlobMagic, sizeof(kBlobMagic)) != 0) return false;
    const uint8_t version = data[4];
    if (version != kBlobVersion && version != kLegacyTestOgnBlobVersion) return false;
    if (data[7] != 0) return false;
    Settings parsed{};
    parsed.relay_mode = static_cast<uplink::RelayMode>(data[5]);
    parsed.feed_source = static_cast<FeedSource>(data[6]);
    parsed.ogn_port = wire::get_uint16(data + 8);
    parsed.adsbfi_port = wire::get_uint16(data + 10);
    parsed.antenna_gain_centi_dbd = static_cast<int16_t>(wire::get_uint16(data + 12));
    parsed.cable_loss_centi_db = static_cast<int16_t>(wire::get_uint16(data + 14));
    const uint8_t* cursor = data + kBlobHeaderBytes;
    read_text(cursor, parsed.wifi_ssid);
    read_text(cursor, parsed.wifi_passphrase);
    read_text(cursor, parsed.station_name);
    read_text(cursor, parsed.ogn_host);
    read_text(cursor, parsed.adsbfi_host);
    if (!valid(parsed)) return false;
    if (version == kLegacyTestOgnBlobVersion &&
        std::strcmp(parsed.ogn_host, "aprs.glidernet.org") == 0 &&
        parsed.ogn_port == kLegacyTestOgnPort)
        parsed.ogn_port = kLiveOgnPort;
    out = parsed;
    return true;
}

int format_settings(link::Command command, const Settings& values, settings::AirAddress address,
                    uint8_t* out, int capacity) {
    const Settings defaults{};
    const bool emit_defaults = command == link::Command::Defaults;
    cbor::Writer writer(out, capacity);
    writer.add_code(link::kCommandKey, command);
    if (address) writer.add_unsigned(link::config_key::kAddress, *address);
    writer.add_text(link::config_key::kStationName, values.station_name);
    writer.add_text(link::config_key::kWifiSsid, values.wifi_ssid);
    writer.add_code(link::config_key::kRelayMode, values.relay_mode);
    writer.add_code(link::config_key::kFeedSource, values.feed_source);
    if (emit_defaults || std::strcmp(values.ogn_host, defaults.ogn_host) != 0)
        writer.add_text(link::config_key::kOgnHost, values.ogn_host);
    if (emit_defaults || values.ogn_port != defaults.ogn_port)
        writer.add_unsigned(link::config_key::kOgnPort, values.ogn_port);
    if (emit_defaults || std::strcmp(values.adsbfi_host, defaults.adsbfi_host) != 0)
        writer.add_text(link::config_key::kAdsbfiHost, values.adsbfi_host);
    if (emit_defaults || values.adsbfi_port != defaults.adsbfi_port)
        writer.add_unsigned(link::config_key::kAdsbfiPort, values.adsbfi_port);
    writer.add_integer(link::config_key::kAntennaGainCentiDbd, values.antenna_gain_centi_dbd);
    writer.add_integer(link::config_key::kCableLossCentiDb, values.cable_loss_centi_db);
    return writer.finish();
}

bool parse_settings(const cbor::Reader& frame, const Settings& base, Settings& out,
                    link::Reason& refusal) {
    const Settings defaults{};
    Settings candidate = base;
    bool dummy = false;
    bool ssid_set = false;
    bool passphrase_set = false;
    bool ogn_host_set = false;
    bool adsbfi_host_set = false;
    if (!read_optional_text(frame, link::set_key::kStationName, candidate.station_name, dummy,
                            refusal) ||
        !read_optional_text(frame, link::set_key::kWifiSsid, candidate.wifi_ssid, ssid_set,
                            refusal) ||
        !read_optional_text(frame, link::set_key::kWifiPassphrase, candidate.wifi_passphrase,
                            passphrase_set, refusal) ||
        !read_optional_text(frame, link::set_key::kOgnHost, candidate.ogn_host, ogn_host_set,
                            refusal) ||
        !read_optional_text(frame, link::set_key::kAdsbfiHost, candidate.adsbfi_host,
                            adsbfi_host_set, refusal))
        return false;
    if (ssid_set && candidate.wifi_ssid[0] == '\0' && !passphrase_set)
        candidate.wifi_passphrase[0] = '\0';
    if (ogn_host_set && candidate.ogn_host[0] == '\0')
        std::memcpy(candidate.ogn_host, defaults.ogn_host, sizeof(candidate.ogn_host));
    if (adsbfi_host_set && candidate.adsbfi_host[0] == '\0')
        std::memcpy(candidate.adsbfi_host, defaults.adsbfi_host, sizeof(candidate.adsbfi_host));

    const Result<uint32_t> relay_mode = frame.read_unsigned(link::set_key::kRelayMode);
    if (relay_mode.status() != Status::NotFound) {
        if (!relay_mode.ok()) {
            refusal = link::Reason::Invalid;
            return false;
        }
        if (relay_mode.value() > static_cast<uint32_t>(uplink::RelayMode::Wide)) {
            refusal = link::Reason::OutOfRange;
            return false;
        }
        candidate.relay_mode = static_cast<uplink::RelayMode>(relay_mode.value());
    }

    const Result<uint32_t> feed_source = frame.read_unsigned(link::set_key::kFeedSource);
    if (feed_source.status() != Status::NotFound) {
        if (!feed_source.ok()) {
            refusal = link::Reason::Invalid;
            return false;
        }
        if (feed_source.value() > static_cast<uint32_t>(FeedSource::Both)) {
            refusal = link::Reason::OutOfRange;
            return false;
        }
        candidate.feed_source = static_cast<FeedSource>(feed_source.value());
    }

    if (!read_optional_u16(frame, link::set_key::kOgnPort, candidate.ogn_port, refusal) ||
        !read_optional_u16(frame, link::set_key::kAdsbfiPort, candidate.adsbfi_port, refusal) ||
        !read_optional_i16(frame, link::set_key::kAntennaGainCentiDbd,
                           candidate.antenna_gain_centi_dbd, refusal) ||
        !read_optional_i16(frame, link::set_key::kCableLossCentiDb, candidate.cable_loss_centi_db,
                           refusal))
        return false;
    if (candidate.ogn_port == 0) candidate.ogn_port = defaults.ogn_port;
    if (candidate.adsbfi_port == 0) candidate.adsbfi_port = defaults.adsbfi_port;

    if (!valid(candidate)) {
        refusal = valid_wifi(candidate) && valid_feeds(candidate) ? link::Reason::OutOfRange
                                                                  : link::Reason::Invalid;
        return false;
    }
    out = candidate;
    return true;
}

}
