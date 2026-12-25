#include "products/skypost/state.h"

namespace skyblip::skypost {

RelayStatusReason relay_status(const StationSnapshot& snapshot) {
    if (snapshot.power.battery_flat) return RelayStatusReason::OffBatteryFlat;
    if (!snapshot.gnss.pps_locked) return RelayStatusReason::TxOffNoPps;
    if (!snapshot.station.activated) return RelayStatusReason::TxOffNotActivated;
    if (!snapshot.relay.airtime_left) return RelayStatusReason::TxOffAirtime;
    if (!snapshot.feed.wifi_connected()) return RelayStatusReason::NoFeedNoWifi;
    if (!snapshot.feed.connected()) return RelayStatusReason::NoFeedSource;
    if (!snapshot.list.fresh) return RelayStatusReason::TxOffListOld;
    if (snapshot.relay.aircraft == 0) return RelayStatusReason::IdleNoAircraft;
    return RelayStatusReason::Relaying;
}

const char* status_text(RelayStatusReason reason, FeedSource source) {
    switch (reason) {
        case RelayStatusReason::OffBatteryFlat: return "OFF battery flat";
        case RelayStatusReason::TxOffNoPps: return "TX OFF no PPS";
        case RelayStatusReason::TxOffNotActivated: return "TX OFF not activated";
        case RelayStatusReason::TxOffAirtime: return "TX OFF airtime";
        case RelayStatusReason::NoFeedNoWifi: return "NO FEED no Wi-Fi";
        case RelayStatusReason::NoFeedSource:
            return source == FeedSource::Ogn ? "NO FEED OGN" : "NO FEED feed";
        case RelayStatusReason::TxOffListOld: return "TX OFF list old";
        case RelayStatusReason::IdleNoAircraft: return "IDLE no aircraft";
        case RelayStatusReason::Relaying: return "RELAYING";
    }
    return "?";
}

const char* status_heading(RelayStatusReason reason) {
    switch (reason) {
        case RelayStatusReason::OffBatteryFlat: return "OFF";
        case RelayStatusReason::TxOffNoPps:
        case RelayStatusReason::TxOffNotActivated:
        case RelayStatusReason::TxOffAirtime:
        case RelayStatusReason::TxOffListOld: return "TX OFF";
        case RelayStatusReason::NoFeedNoWifi:
        case RelayStatusReason::NoFeedSource: return "NO FEED";
        case RelayStatusReason::IdleNoAircraft: return "IDLE";
        case RelayStatusReason::Relaying: return "RELAYING";
    }
    return "?";
}

}
