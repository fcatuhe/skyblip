#include <cstring>
#include <initializer_list>

#include "boards/lilygo/t_beam_supreme/glass.h"
#include "doctest/doctest.h"
#include "hardware/parts/sh1106/model.h"
#include "hardware/parts/sh1106/sh1106.h"
#include "products/skypost/pages/pages.h"
#include "products/skypost/services/screen.h"
#include "products/skypost/state.h"
#include "test/support/glass_text.h"
#include "test/support/skypost_rig.h"
#include "ui/canvas.h"

using namespace skyblip;
using skypost::RelayStatusReason;
using skypost::ScreenLight;
using skypost::ScreenService;
using skypost::StationSnapshot;
using skypost::UpdateStage;
using skypost::pages::Page;

namespace {

using Oled = ui::Bitmap<64, 128>;
using Tft = ui::Bitmap<240, 320>;

constexpr Page kPages[] = {Page::Home,  Page::Qnh,     Page::Power, Page::Network,
                           Page::Radio, Page::Station, Page::Update};

StationSnapshot usual() {
    StationSnapshot snapshot{};
    snapshot.power.read = true;
    snapshot.power.external_power = true;
    snapshot.power.charging = true;
    snapshot.power.charger_obeys = true;
    snapshot.power.percent_valid = true;
    snapshot.power.percent = 100;
    snapshot.power.battery_mv = 3987;
    snapshot.power.charge = power::ChargeCondition::Ok;
    snapshot.power.box_temperature_dc = 234;
    snapshot.power.hours_left = 21;
    snapshot.gnss.fix_valid = true;
    snapshot.gnss.fix_mode = 3;
    snapshot.gnss.satellites = 11;
    snapshot.gnss.pps_locked = true;
    snapshot.gnss.geoid_measured = true;
    snapshot.gnss.geoid_separation_m = 48;
    snapshot.gnss.vdop_e2 = 140;
    snapshot.gnss.altitude_msl_mm = 49000;
    snapshot.gnss.position = uplink::StationPosition{448283000, -7156000, 97};
    snapshot.baro.seen = true;
    snapshot.baro.fresh = true;
    snapshot.baro.pressure_mpa = 102850000;
    snapshot.baro.temperature_dc = 234;
    snapshot.baro.pressure_altitude_m = -126;
    snapshot.baro.qnh_mpa = 103420000;
    snapshot.baro.metar.fresh = true;
    std::strcpy(snapshot.baro.metar.icao, "LFBD");
    snapshot.baro.metar.distance_km = 2;
    snapshot.baro.metar.observed_utc_s = kBaseUtcS;
    snapshot.baro.metar.qnh_hpa = 1034;
    snapshot.feed.wifi.status = ports::WifiStatus::Connected;
    snapshot.feed.wifi.rssi_dbm = -61;
    snapshot.feed.wifi.ip_v4 = 0xC0A80117;
    std::strcpy(snapshot.feed.wifi.ssid, "Clubhouse");
    snapshot.feed.ogn_connected = true;
    snapshot.feed.aircraft_per_min = 148;
    snapshot.list = {true, true, kBaseUtcS, 361};
    snapshot.relay.aircraft = 23;
    snapshot.relay.radio_healthy = true;
    snapshot.relay.airtime_permille = 21;
    snapshot.relay.packets_per_min = 180;
    snapshot.relay.deferrals = 7;
    snapshot.relay.conducted_dbm = 22;
    snapshot.relay.erp_centi_dbm = 2350;
    snapshot.relay.median_age_ms = 2400;
    std::strcpy(snapshot.station.slug, "post-000012");
    std::strcpy(snapshot.station.name, "Hangar roof");
    snapshot.station.address = 0x000012;
    snapshot.station.activated = true;
    snapshot.station.version = {0, 4, 1, 123};
    snapshot.station.reset_reason = power::ResetReason::PowerOn;
    snapshot.station.uptime_s = 12 * 86400 + 3 * 3600;
    snapshot.update.confirmed = true;
    snapshot.update.checked_s_ago = 3 * 3600 + 12 * 60;
    return snapshot;
}

StationSnapshot widest() {
    StationSnapshot snapshot = usual();
    snapshot.power.box_temperature_dc = -123;
    snapshot.power.charging = false;
    snapshot.power.charge = power::ChargeCondition::Unknown;
    snapshot.power.hours_left = 1000;
    snapshot.gnss.satellites = 99;
    snapshot.gnss.geoid_measured = false;
    snapshot.gnss.geoid_separation_m = -107;
    snapshot.gnss.vdop_e2 = 9999;
    snapshot.gnss.altitude_msl_mm = 18000000;
    snapshot.gnss.position = uplink::StationPosition{448283000, -7156000, 17893};
    snapshot.baro.seen = true;
    snapshot.baro.fresh = true;
    snapshot.baro.pressure_mpa = 110000000;
    snapshot.baro.temperature_dc = -400;
    snapshot.baro.pressure_altitude_m = 10109;
    snapshot.baro.qnh_mpa = 110000000;
    snapshot.baro.metar.fresh = true;
    std::strcpy(snapshot.baro.metar.icao, "LFBD");
    snapshot.baro.metar.distance_km = 999;
    snapshot.baro.metar.observed_utc_s = kBaseUtcS;
    snapshot.baro.metar.qnh_hpa = 950;
    snapshot.feed.wifi.rssi_dbm = -100;
    snapshot.feed.wifi.ip_v4 = 0xFFFFFFFF;
    std::strcpy(snapshot.feed.wifi.ssid, "0123456789ABCDEFGHIJ0123456789AB");
    snapshot.feed.source = skypost::FeedSource::Both;
    snapshot.feed.aircraft_per_min = 99999;
    snapshot.feed.last_error = ports::FeedError::NoNetwork;
    snapshot.relay.mode = uplink::RelayMode::Wide;
    snapshot.relay.aircraft = uplink::RelayTable::kCapacity;
    snapshot.relay.airtime_permille = 1000;
    snapshot.relay.packets_per_min = 240;
    snapshot.relay.deferrals = UINT32_MAX;
    snapshot.relay.erp_centi_dbm = -1000;
    snapshot.relay.conducted_dbm = -5;
    snapshot.relay.median_age_ms = 10000;
    std::strcpy(snapshot.station.name, "0123456789ABCDEFGHIJ012");
    snapshot.station.address = 0x00FFFF;
    snapshot.station.version = {9, 99, 99, 99999};
    snapshot.station.uptime_s = UINT32_MAX;
    snapshot.station.reset_reason = power::ResetReason::ChargerWake;
    snapshot.list.fresh = false;
    snapshot.update.confirmed = false;
    snapshot.update.offered = ports::ImageVersion{9, 99, 99, 99999};
    snapshot.update.stage = UpdateStage::Waiting;
    snapshot.update.checked_s_ago = 99 * 86400 + 23 * 3600;
    return snapshot;
}

bool reads(const ui::Canvas& canvas, const char* text, bool ink = true) {
    const int scale = skypost::pages::Upright::of(canvas.width(), canvas.height()).scale;
    return reads_in(canvas, text, 0, 0, canvas.width(), canvas.height(), scale, ink);
}

void reads_all(Page page, const StationSnapshot& snapshot,
               std::initializer_list<const char*> texts) {
    Oled oled;
    Tft tft;
    CHECK(render(oled, page, snapshot).fits());
    CHECK(render(tft, page, snapshot).fits());
    for (const char* text : texts) {
        CAPTURE(text);
        CHECK(reads(oled, text));
        CHECK(reads(tft, text));
    }
}

StationSnapshot with_reason(StationSnapshot snapshot, RelayStatusReason reason) {
    switch (reason) {
        case RelayStatusReason::OffBatteryFlat: snapshot.power.battery_flat = true; break;
        case RelayStatusReason::TxOffNoPps: snapshot.gnss.pps_locked = false; break;
        case RelayStatusReason::TxOffNotActivated: snapshot.station.activated = false; break;
        case RelayStatusReason::TxOffAirtime: snapshot.relay.airtime_left = false; break;
        case RelayStatusReason::NoFeedNoWifi: snapshot.feed.wifi.status = {}; break;
        case RelayStatusReason::NoFeedSource:
            snapshot.feed.ogn_connected = false;
            snapshot.feed.adsbfi_connected = false;
            break;
        case RelayStatusReason::TxOffListOld: snapshot.list.fresh = false; break;
        case RelayStatusReason::IdleNoAircraft: snapshot.relay.aircraft = 0; break;
        case RelayStatusReason::Relaying: snapshot.list.fresh = true; break;
    }
    return snapshot;
}

}

TEST_CASE("skypost pages: the home page opens on the station's name and what it relays" *
          doctest::test_suite("main")) {
    reads_all(Page::Home, usual(),
              {"SKYPOST", "DECK 0012", "23 IN VIEW", "USB 100%", "3D 11 SAT", "PPS OK", "WIFI -61",
               "FEED OK", "180/MIN", "AIR 2.1%"});
    StationSnapshot unactivated = usual();
    unactivated.station.activated = false;
    unactivated.station.address = 0;
    reads_all(Page::Home, unactivated, {"SKYPOST", "DECK ----"});
    reads_all(Page::Radio, unactivated, {"ID ------"});
    Oled oled;
    render(oled, Page::Home, usual());
    CHECK(reads(oled, "RELAYING", false));
    CHECK_FALSE(reads(oled, "WIDE", false));
}

TEST_CASE("skypost pages: the QNH page shows the pressure, the altitude and their sensors" *
          doctest::test_suite("main")) {
    reads_all(Page::Qnh, usual(),
              {"QNH", "1034.2 HPA", "LFBD 1034", "DIFF +0.2", "QFE 1028.5", "PA -126M", "T 23.4 C",
               "MSL 49M", "HAE 97M", "GEO +48M", "3D 11 SAT", "VDOP 1.4"});
    Oled oled;
    render(oled, Page::Qnh, usual());
    CHECK(reads(oled, "QNH 1034", false));

    StationSnapshot snapshot = usual();
    snapshot.gnss.geoid_measured = false;
    reads_all(Page::Qnh, snapshot, {"GEO +48M?"});

    snapshot.baro.qnh_mpa.reset();
    reads_all(Page::Qnh, snapshot, {"QNH ----", "OUT RANGE", "LFBD 1034", "LFBD 2KM"});

    snapshot.gnss.altitude_msl_mm.reset();
    reads_all(Page::Qnh, snapshot, {"QNH ----", "NO 3D ALT", "MSL --", "LFBD 2KM"});

    snapshot.baro.metar.fresh = false;
    snapshot.baro.fresh = false;
    snapshot.baro.pressure_altitude_m.reset();
    snapshot.baro.temperature_dc.reset();
    reads_all(Page::Qnh, snapshot,
              {"QNH ----", "BARO STALE", "METAR --", "QFE --", "PA --", "T --"});

    snapshot.baro.seen = false;
    reads_all(Page::Qnh, snapshot, {"QNH ----", "NO BARO", "METAR --", "DIFF --"});
}

TEST_CASE("skypost pages: the power page gives the cell, the charge and the hours left" *
          doctest::test_suite("main")) {
    reads_all(
        Page::Power, usual(),
        {"POWER", "USB 100%", "CELL 3.98V", "CHARGING", "BOX", "23.4 C", "CELL LASTS", "21 H"});
    StationSnapshot snapshot = usual();
    snapshot.power.charging = false;
    reads_all(Page::Power, snapshot, {"NO CHARGE", "FULL"});
    snapshot.power.charge = power::ChargeCondition::TooCold;
    reads_all(Page::Power, snapshot, {"NO CHARGE", "COLD"});
    snapshot.power.charge = power::ChargeCondition::TooHot;
    reads_all(Page::Power, snapshot, {"NO CHARGE", "HOT"});
    snapshot.power.charge = power::ChargeCondition::Unknown;
    reads_all(Page::Power, snapshot, {"NO CHARGE", "NO TEMP"});
    snapshot.power.charger_obeys = false;
    reads_all(Page::Power, snapshot, {"NO CHARGE", "NO CONTROL"});
    snapshot.power.external_power = false;
    reads_all(Page::Power, snapshot, {"BAT 100%", "ON CELL"});
}

TEST_CASE("skypost pages: the network page gives the Wi-Fi, the address and the feeds" *
          doctest::test_suite("main")) {
    reads_all(Page::Network, usual(),
              {"NETWORK", "CLUBHOUSE", "WIFI -61", "192.168.", "1.23", "OGN OK", "IN 148/M",
               "LAST ERROR", "NONE"});
    StationSnapshot snapshot = usual();
    snapshot.feed.source = skypost::FeedSource::Both;
    snapshot.feed.last_error = ports::FeedError::TimedOut;
    reads_all(Page::Network, snapshot, {"OGN OK", "ADSB.FI NO", "TIMED OUT"});
}

TEST_CASE("skypost pages: the radio page gives the power, the pace and the sender" *
          doctest::test_suite("main")) {
    reads_all(Page::Radio, usual(),
              {"RADIO", "NORMAL", "ERP", "23.5 DBM", "PIN 22DBM", "3.0/S SENT", "DEFERRED", "7",
               "AGE 2.4S", "ID 000012"});
    StationSnapshot snapshot = usual();
    snapshot.relay.radio_healthy = false;
    reads_all(Page::Radio, snapshot, {"RADIO BAD"});
    reads_all(Page::Home, snapshot, {"RADIO BAD"});
}

TEST_CASE("skypost pages: the station page gives the name, the firmware and the list's date" *
          doctest::test_suite("main")) {
    reads_all(Page::Station, usual(),
              {"STATION", "HANGAR", "ROOF", "0.4.1", "+123", "DEV KEY", "UP 12D 3H", "RESET",
               "POWER ON", "LIST OK", "2026-08-02"});
    StationSnapshot snapshot = usual();
    snapshot.list = {};
    snapshot.station.production_key = true;
    reads_all(Page::Station, snapshot, {"LIST NONE", "PROD KEY"});
}

TEST_CASE("skypost pages: the station page names the key its bootloader enforces" *
          doctest::test_suite("main")) {
    for (const bool release : {false, true}) {
        CAPTURE(release);
        TBeamRig rig;
        rig.dfu.release = release;
        rig.bring_up();
        while (rig.product.screen().page() != Page::Station) rig.press();
        CHECK(rig.snapshot().station.production_key == release);
        CHECK(reads(rig.product.canvas(), "PROD KEY") == release);
        CHECK(reads(rig.product.canvas(), "DEV KEY") != release);

        REQUIRE(rig.product.apply(rig.settings));
        rig.seconds(2);
        CHECK(reads(rig.product.canvas(), "PROD KEY") == release);
    }
}

TEST_CASE("skypost pages: the update page gives the offer, the progress and the last check" *
          doctest::test_suite("main")) {
    reads_all(Page::Update, usual(),
              {"UPDATE", "RUNS", "0.4.1", "+123", "CONFIRMED", "OFFER NONE", "UP TO DATE",
               "CHECKED", "3H 12M"});
    StationSnapshot snapshot = usual();
    snapshot.update.offered = ports::ImageVersion{0, 5, 0, 130};
    snapshot.update.stage = UpdateStage::Downloading;
    snapshot.update.progress_percent = 45;
    reads_all(Page::Update, snapshot, {"OFFER", "0.5.0", "+130", "DOWNLOAD", "45%"});
    snapshot.update.stage = UpdateStage::RollingBack;
    snapshot.update.confirmed = false;
    reads_all(Page::Update, snapshot, {"NOT PROVEN", "ROLLING", "BACK"});
}

TEST_CASE("skypost pages: no page cuts a word or a row, whatever it has to show" *
          doctest::test_suite("main")) {
    for (int raw = 0; raw <= static_cast<int>(RelayStatusReason::Relaying); raw++) {
        CAPTURE(raw);
        const StationSnapshot snapshot = with_reason(widest(), static_cast<RelayStatusReason>(raw));
        for (const Page page : kPages) {
            CAPTURE(int(page));
            Oled oled;
            Tft tft;
            CHECK(render(oled, page, snapshot).fits());
            CHECK(render(tft, page, snapshot).fits());
        }
    }
    for (int raw = 0; raw <= static_cast<int>(UpdateStage::RollingBack); raw++) {
        CAPTURE(raw);
        StationSnapshot snapshot = widest();
        snapshot.update.stage = static_cast<UpdateStage>(raw);
        snapshot.update.progress_percent = 100;
        Oled oled;
        CHECK(render(oled, Page::Update, snapshot).fits());
    }
    for (int raw = 0; raw <= static_cast<int>(power::ResetReason::Debug); raw++) {
        CAPTURE(raw);
        StationSnapshot snapshot = widest();
        snapshot.station.reset_reason = static_cast<power::ResetReason>(raw);
        Oled oled;
        CHECK(render(oled, Page::Station, snapshot).fits());
    }
    for (int raw = 0; raw <= static_cast<int>(ports::FeedError::LineTooLong); raw++) {
        CAPTURE(raw);
        StationSnapshot snapshot = widest();
        snapshot.feed.last_error = static_cast<ports::FeedError>(raw);
        Oled oled;
        CHECK(render(oled, Page::Network, snapshot).fits());
    }
}

TEST_CASE("skypost pages: a station's name breaks between words, or anywhere if it must") {
    StationSnapshot snapshot = usual();
    std::strcpy(snapshot.station.name, "aaaaa bbbbb ccccc ddddd");
    reads_all(Page::Station, snapshot, {"AAAAA BBBB", "B CCCCC DD", "DDD"});
    std::strcpy(snapshot.station.name, "Segelfluggelaende");
    reads_all(Page::Station, snapshot, {"SEGELFLUGG", "ELAENDE"});
}

TEST_CASE("skypost pages: text keeps clear of both edges of an upright glass") {
    StationSnapshot snapshot = widest();
    snapshot.relay.mode = uplink::RelayMode::Normal;
    for (const Page page : {Page::Power, Page::Network, Page::Station, Page::Update}) {
        CAPTURE(int(page));
        Oled oled;
        render(oled, page, snapshot);
        int inked_rows = 0;
        for (int y = 0; y < Oled::kHeight; y++) {
            const bool divider = oled.get_pixel(0, y) && oled.get_pixel(63, y);
            inked_rows += divider ? 1 : 0;
            if (divider) continue;
            CHECK_FALSE(oled.get_pixel(0, y));
            CHECK_FALSE(oled.get_pixel(1, y));
            CHECK_FALSE(oled.get_pixel(62, y));
            CHECK_FALSE(oled.get_pixel(63, y));
        }
        CHECK(inked_rows >= 2);
        CHECK(inked_rows <= skypost::pages::kMaxDividers);
    }
}

TEST_CASE("skypost pages: wide mode stands in a banner over the state, relaying or not" *
          doctest::test_suite("main")) {
    StationSnapshot snapshot = usual();
    snapshot.relay.mode = uplink::RelayMode::Wide;
    Oled oled;
    render(oled, Page::Home, snapshot);
    CHECK(reads(oled, "WIDE", false));
    CHECK(reads(oled, "RELAYING", false));
    snapshot.gnss.pps_locked = false;
    render(oled, Page::Home, snapshot);
    CHECK(reads(oled, "WIDE", false));
    CHECK(reads(oled, "TX OFF", false));
    render(oled, Page::Radio, snapshot);
    CHECK(reads(oled, "WIDE", false));
    Tft tft;
    render(tft, Page::Home, snapshot);
    CHECK(reads(tft, "WIDE", false));
}

TEST_CASE("skypost pages: when it is not relaying the home page names the reason in full" *
          doctest::test_suite("main")) {
    const struct {
        RelayStatusReason reason;
        const char* heading;
        std::initializer_list<const char*> words;
    } rows[] = {
        {RelayStatusReason::OffBatteryFlat, "OFF", {"BATTERY", "FLAT"}},
        {RelayStatusReason::TxOffNoPps, "TX OFF", {"NO PPS"}},
        {RelayStatusReason::TxOffNotActivated, "TX OFF", {"NOT", "ACTIVATED"}},
        {RelayStatusReason::TxOffAirtime, "TX OFF", {"AIRTIME"}},
        {RelayStatusReason::NoFeedNoWifi, "NO FEED", {"NO WI-FI"}},
        {RelayStatusReason::NoFeedSource, "NO FEED", {"OGN"}},
        {RelayStatusReason::TxOffListOld, "TX OFF", {"LIST OLD"}},
        {RelayStatusReason::IdleNoAircraft, "IDLE", {"NO", "AIRCRAFT"}},
    };
    for (const auto& row : rows) {
        CAPTURE(row.heading);
        Oled oled;
        render(oled, Page::Home, with_reason(usual(), row.reason));
        CHECK(reads(oled, row.heading, false));
        for (const char* word : row.words) {
            CAPTURE(word);
            CHECK(reads(oled, word));
        }
    }
}

TEST_CASE("skypost glass: the upright page fills the panel turned a quarter, pixel for pixel" *
          doctest::test_suite("main")) {
    models::Sh1106 chip;
    parts::Sh1106 panel{chip};
    REQUIRE(panel.begin() == Status::Ok);
    boards::t_beam_supreme::Glass glass{panel};
    Oled oled;
    render(oled, Page::Home, usual());
    glass.present(oled, ports::Refresh::Partial, 0);
    int wrong = 0;
    for (int y = 0; y < Oled::kHeight; y++)
        for (int x = 0; x < Oled::kWidth; x++)
            wrong += chip.lit(127 - y, x) != oled.get_pixel(x, y);
    CHECK(wrong == 0);
    CHECK(chip.lit_pixels() == oled.count_black());
}

TEST_CASE("skypost glass: the four corners of the page land on the four corners of the panel") {
    models::Sh1106 chip;
    parts::Sh1106 panel{chip};
    REQUIRE(panel.begin() == Status::Ok);
    boards::t_beam_supreme::Glass glass{panel};
    const struct {
        int x, y, column, row;
    } corners[] = {{0, 0, 127, 0}, {63, 0, 127, 63}, {0, 127, 0, 0}, {63, 127, 0, 63}};
    for (const auto& corner : corners) {
        CAPTURE(corner.x);
        CAPTURE(corner.y);
        Oled oled;
        oled.clear();
        oled.set_pixel(corner.x, corner.y, true);
        glass.present(oled, ports::Refresh::Partial, 0);
        CHECK(chip.lit_pixels() == 1);
        CHECK(chip.lit(corner.column, corner.row));
    }
}

TEST_CASE("skypost screen: it dims after 2 minutes and sleeps after 10" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    CHECK(rig.oled.display_on);
    CHECK(rig.oled.contrast == parts::Sh1106::kContrastNormal);
    rig.rest(ScreenService::kScreenDimSettleMs - 5000);
    CHECK(rig.oled.contrast == parts::Sh1106::kContrastNormal);
    rig.rest(5000);
    CHECK(rig.oled.contrast == parts::Sh1106::kContrastDimmed);
    CHECK(rig.product.screen().light() == ScreenLight::Dimmed);
    rig.rest(ScreenService::kScreenSleepSettleMs - ScreenService::kScreenDimSettleMs - 5000);
    CHECK(rig.oled.display_on);
    rig.rest(5000);
    CHECK_FALSE(rig.oled.display_on);
    CHECK(rig.oled.lit_pixels() == 0);
}

TEST_CASE("skypost screen: a press wakes it on the same page and the next one turns the page" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.press();
    CHECK(rig.product.screen().page() == Page::Qnh);
    rig.rest(ScreenService::kScreenSleepSettleMs);
    REQUIRE_FALSE(rig.oled.display_on);
    rig.press();
    CHECK(rig.oled.display_on);
    CHECK(rig.oled.contrast == parts::Sh1106::kContrastNormal);
    CHECK(rig.product.screen().page() == Page::Qnh);
    rig.press();
    CHECK(rig.product.screen().page() == Page::Power);
    rig.rest(ScreenService::kScreenDimSettleMs);
    CHECK(rig.oled.contrast == parts::Sh1106::kContrastDimmed);
    rig.press();
    CHECK(rig.oled.contrast == parts::Sh1106::kContrastNormal);
    CHECK(rig.product.screen().page() == Page::Power);
}

TEST_CASE("skypost screen: seven presses go round the seven pages") {
    TBeamRig rig;
    rig.bring_up();
    for (int i = 1; i <= skypost::pages::kPageCount; i++) {
        rig.press();
        CHECK(int(rig.product.screen().page()) == i % skypost::pages::kPageCount);
    }
}

TEST_CASE("skypost screen: a flat station leaves the reason on the glass" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.power.external_power = false;
    rig.bring_up();
    rig.press();
    rig.power.battery_mv = power::kFlatMv - 10;
    rig.seconds(5);
    CHECK(reads(rig.product.canvas(), "OFF", false));
    CHECK(reads(rig.product.canvas(), "BATTERY"));
}
