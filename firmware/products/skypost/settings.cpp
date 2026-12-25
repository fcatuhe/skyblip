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
constexpr uint8_t kBlobVersion = 1;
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
    if (std::memcmp(data, kBlobMagic, sizeof(kBlobMagic)) != 0 || data[4] != kBlobVersion)
        return false;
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
    out = parsed;
    return true;
}

}
