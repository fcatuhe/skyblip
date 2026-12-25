#include "products/skypost/settings.h"

#include <algorithm>

#include "core/settings/address.h"
#include "core/util/format.h"

namespace skyblip::skypost {

namespace {

constexpr size_t kShortestPassphraseBytes = 8;
constexpr int16_t kAntennaGainFloorCentiDbd = -1000;
constexpr int16_t kAntennaGainCeilingCentiDbd = 1500;
constexpr int16_t kCableLossCeilingCentiDb = 1000;
constexpr uint8_t kSlugHexDigits = 6;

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

}
