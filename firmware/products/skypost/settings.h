#ifndef SKYBLIP_PRODUCTS_SKYPOST_SETTINGS_H
#define SKYBLIP_PRODUCTS_SKYPOST_SETTINGS_H

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/comms/link_registry.h"
#include "core/settings/address.h"
#include "core/settings/blob.h"
#include "core/uplink/relay_table.h"
#include "core/util/cbor.h"
#include "core/util/result.h"

namespace skyblip::skypost {

enum class FeedSource : uint8_t { Ogn = 0, AdsbFi = 1, Both = 2 };

constexpr bool reads_ogn(FeedSource source) { return source != FeedSource::AdsbFi; }
constexpr bool reads_adsbfi(FeedSource source) { return source != FeedSource::Ogn; }

constexpr size_t kStationSlugBytes = sizeof("post-00xxxx");
constexpr uint8_t kBlobVersion = 3;
constexpr size_t kLegacySettingsBlobBytes = 266;
constexpr size_t kSettingsPayloadBytes = 261;
constexpr size_t kSettingsBlobBytes = settings::blob_bytes(kSettingsPayloadBytes);

struct Settings {
    char wifi_ssid[33]{};
    char wifi_passphrase[65]{};
    char station_name[24]{};
    uplink::RelayMode relay_mode{uplink::RelayMode::Normal};
    FeedSource feed_source{FeedSource::Ogn};
    char ogn_host[64]{"aprs.glidernet.org"};
    uint16_t ogn_port{14580};
    char adsbfi_host[64]{"opendata.adsb.fi"};
    uint16_t adsbfi_port{443};
    int16_t antenna_gain_centi_dbd{200};
    int16_t cable_loss_centi_db{50};
};

size_t station_slug(std::optional<uint16_t> serial, char* out, size_t cap);

bool valid_wifi(const Settings& settings);
bool valid_feeds(const Settings& settings);
bool valid_antenna(const Settings& settings);
bool valid(const Settings& settings);

size_t to_blob(const Settings& settings, uint8_t* out, size_t capacity);
Status from_blob(const uint8_t* data, size_t bytes, Settings& out);
size_t to_legacy_v2_blob(const Settings& settings, uint8_t* out, size_t capacity);
bool from_legacy_blob(const uint8_t* data, size_t bytes, Settings& out);

void write_settings_fields(cbor::Writer& writer, const Settings& values,
                           settings::AirAddress address, bool emit_defaults);
int format_settings(link::Command command, const Settings& values, settings::AirAddress address,
                    uint8_t* out, int capacity);
bool parse_settings(const cbor::Reader& frame, const Settings& base, Settings& out,
                    link::Reason& refusal);
void describe_settings_change(const Settings& previous, const Settings& candidate, char* out,
                              int capacity);

}

#endif
