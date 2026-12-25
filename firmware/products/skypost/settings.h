#ifndef SKYBLIP_PRODUCTS_SKYPOST_SETTINGS_H
#define SKYBLIP_PRODUCTS_SKYPOST_SETTINGS_H

#include <cstddef>
#include <cstdint>

#include "core/uplink/relay_table.h"

namespace skyblip::skypost {

enum class FeedSource : uint8_t { Ogn = 0, AdsbFi = 1, Both = 2 };

constexpr bool reads_ogn(FeedSource source) { return source != FeedSource::AdsbFi; }
constexpr bool reads_adsbfi(FeedSource source) { return source != FeedSource::Ogn; }

constexpr size_t kStationSlugBytes = sizeof("post-00xxxx");

struct Settings {
    char wifi_ssid[33]{};
    char wifi_passphrase[65]{};
    char station_name[24]{};
    uplink::RelayMode relay_mode{uplink::RelayMode::Normal};
    FeedSource feed_source{FeedSource::Ogn};
    char ogn_host[64]{"aprs.glidernet.org"};
    uint16_t ogn_port{15580};
    char adsbfi_host[64]{"opendata.adsb.fi"};
    uint16_t adsbfi_port{443};
    int16_t antenna_gain_centi_dbd{200};
    int16_t cable_loss_centi_db{50};
    bool activated{false};
    uint16_t station_serial{0};
    bool production_key{false};

    bool may_transmit() const { return activated && station_serial != 0; }
    size_t station_slug(char* out, size_t cap) const;
};

bool valid_wifi(const Settings& settings);
bool valid_feeds(const Settings& settings);
bool valid_antenna(const Settings& settings);
bool valid(const Settings& settings);

}

#endif
