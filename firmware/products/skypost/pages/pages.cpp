#include "products/skypost/pages/pages.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>

#include "core/dfu/update.h"
#include "core/settings/address.h"
#include "core/units/units.h"
#include "core/util/format.h"
#include "protocols/common/geometry.h"

namespace skyblip::skypost::pages {

namespace {

constexpr size_t kWordBytes = 16;
constexpr uint32_t kSecondsPerMinute = 60;
constexpr uint32_t kSecondsPerHour = 3600;
constexpr uint32_t kSecondsPerDay = 86400;
constexpr uint32_t kDaysAloneFrom = 100;
constexpr int kNameRows = 3;

class Row {
   public:
    Row& text(const char* word) {
        while (*word != '\0') add(*word++);
        return *this;
    }

    Row& number(uint32_t value, uint8_t digits = 1, uint8_t fraction = 0) {
        char word[kWordBytes];
        word[format_unsigned(word, value, digits, fraction)] = '\0';
        return text(word);
    }

    Row& signed_number(int32_t value, uint8_t digits = 1, uint8_t fraction = 0,
                       bool plus_sign = false) {
        char word[kWordBytes];
        word[format_signed(word, value, digits, fraction, plus_sign)] = '\0';
        return text(word);
    }

    Row& hex(uint32_t value, uint8_t digits) {
        char word[kWordBytes];
        word[format_hex(word, value, digits)] = '\0';
        return text(word);
    }

    void add(char character) {
        cut = cut || length == kRowCharacters;
        if (cut) return;
        characters[length++] = character;
    }

    char characters[kRowCharacters + 1]{};
    int length{0};
    bool banner{false};
    bool divided{false};
    bool cut{false};
};

class Sheet {
   public:
    Row& row() {
        overflowed_ = overflowed_ || used_ == kMaxRows;
        if (!overflowed_) used_++;
        Row& added = rows_[static_cast<size_t>(used_ - 1)];
        added = Row{};
        return added;
    }

    Row& row(const char* text) { return row().text(text); }

    void banner(const char* text) { row(text).banner = true; }

    void divide() {
        rows_[static_cast<size_t>(used_ - 1)].divided = true;
        dividers_++;
    }

    void title(const char* text) {
        row(text);
        divide();
    }

    void words(const char* text) {
        Row* into = &row();
        while (*text != '\0') {
            const int bytes = static_cast<int>(std::strcspn(text, " "));
            const int gap = into->length > 0 ? 1 : 0;
            if (gap == 1 && into->length + gap + bytes > kRowCharacters) {
                into = &row();
            } else if (gap == 1) {
                into->add(' ');
            }
            for (int i = 0; i < bytes; i++) into->add(text[i]);
            text += bytes;
            text += std::strspn(text, " ");
        }
    }

    void letters(const char* text) {
        while (*text != '\0') {
            Row& into = row();
            while (*text != '\0' && into.length < kRowCharacters) into.add(*text++);
        }
    }

    void name(const char* text, int most_rows) {
        Sheet worded = *this;
        worded.words(text);
        if (!worded.used().cut && worded.used_ - used_ <= most_rows) {
            *this = worded;
        } else {
            letters(text);
        }
    }

    const Row& at(int index) const { return rows_[static_cast<size_t>(index)]; }

    RowsUsed used() const {
        const bool cut = overflowed_ || std::any_of(rows_.begin(), rows_.begin() + used_,
                                                    [](const Row& written) { return written.cut; });
        return {used_, dividers_, cut};
    }

   private:
    std::array<Row, kMaxRows> rows_{};
    int used_{0};
    int dividers_{0};
    bool overflowed_{false};
};

void add_supply(Sheet& sheet, const PowerState& power) {
    if (!power.read) {
        sheet.row("No power?");
        return;
    }
    Row& row = sheet.row(power.external_power ? "USB " : "BAT ");
    if (power.percent_valid) {
        row.number(power.percent).text("%");
    } else {
        row.text("--%");
    }
}

void add_status(Sheet& sheet, const StationSnapshot& snapshot) {
    const RelayStatusReason reason = relay_status(snapshot);
    const char* heading = status_heading(reason);
    if (snapshot.relay.mode == uplink::RelayMode::Wide) sheet.banner("WIDE");
    sheet.banner(heading);
    if (reason == RelayStatusReason::Relaying) {
        sheet.row().number(static_cast<uint32_t>(snapshot.relay.aircraft)).text(" in view");
    } else {
        sheet.words(status_text(reason, snapshot.feed.source) + std::strlen(heading) + 1);
    }
}

void add_airtime(Sheet& sheet, uint32_t permille) {
    sheet.row("Air ").number(permille, 2, 1).text("%");
}

void add_date(Sheet& sheet, uint32_t utc_s) {
    const std::chrono::year_month_day date{
        std::chrono::sys_days{std::chrono::days{utc_s / kSecondsPerDay}}};
    sheet.row()
        .number(static_cast<uint32_t>(static_cast<int>(date.year())))
        .text("-")
        .number(static_cast<unsigned>(date.month()), 2)
        .text("-")
        .number(static_cast<unsigned>(date.day()), 2);
}

void add_duration(Row& row, uint32_t seconds) {
    const uint32_t days = seconds / kSecondsPerDay;
    const uint32_t hours = seconds % kSecondsPerDay / kSecondsPerHour;
    if (days >= kDaysAloneFrom) {
        row.number(days).text("d");
    } else if (days > 0) {
        row.number(days).text("d ").number(hours).text("h");
    } else if (hours > 0) {
        row.number(hours).text("h ");
        row.number(seconds % kSecondsPerHour / kSecondsPerMinute).text("m");
    } else {
        row.number(seconds / kSecondsPerMinute).text("m");
    }
}

template <class Write>
void add_metric(Sheet& sheet, const char* label, bool valid, Write write) {
    Row& row = sheet.row(label);
    if (valid)
        write(row);
    else
        row.text("--");
}

void add_version(Sheet& sheet, const ports::ImageVersion& version) {
    char word[dfu::kVersionTextBytes];
    if (dfu::format_version(version, word, sizeof(word)) == 0) {
        sheet.row("?");
        return;
    }
    char* build = std::strchr(word, '+');
    if (!build) {
        sheet.row(word);
        return;
    }
    *build = '\0';
    sheet.row(word);
    *build = '+';
    sheet.row(build);
}

void add_fix(Sheet& sheet, const GnssState& gnss) {
    if (!gnss.fix_valid) {
        sheet.row("No fix");
        return;
    }
    sheet.row(gnss.fix_mode >= 3 ? "3D " : "2D ").number(gnss.satellites).text(" sat");
}

void add_signal(Sheet& sheet, const FeedState& feed) {
    if (feed.wifi_connected()) {
        sheet.row("WiFi ").signed_number(feed.wifi.rssi_dbm);
    } else {
        sheet.row("WiFi down");
    }
}

void add_charge(Sheet& sheet, const PowerState& power) {
    if (!power.read) return;
    if (!power.external_power) {
        sheet.row("On cell");
        return;
    }
    if (power.charging) {
        sheet.row("Charging");
        return;
    }
    sheet.row("No charge");
    if (!power.charger_obeys) {
        sheet.row("no control");
        return;
    }
    switch (power.charge) {
        case power::ChargeCondition::TooCold: sheet.row("cold"); return;
        case power::ChargeCondition::TooHot: sheet.row("hot"); return;
        case power::ChargeCondition::Ok: sheet.row("full"); return;
        case power::ChargeCondition::Unknown: sheet.row("no temp"); return;
    }
}

const char* error_text(ports::FeedError error) {
    switch (error) {
        case ports::FeedError::None: return "none";
        case ports::FeedError::NoNetwork: return "no network";
        case ports::FeedError::NameNotResolved: return "no name";
        case ports::FeedError::ConnectionRefused: return "refused";
        case ports::FeedError::TimedOut: return "timed out";
        case ports::FeedError::ClosedByServer: return "closed";
        case ports::FeedError::RequestRejected: return "rejected";
        case ports::FeedError::LineTooLong: return "long line";
    }
    return "?";
}

const char* stage_text(UpdateStage stage) {
    switch (stage) {
        case UpdateStage::OnTrial: return "On trial";
        case UpdateStage::UpToDate: return "Up to date";
        case UpdateStage::Waiting: return "Waits for quiet sky";
        case UpdateStage::Downloading: return "Download";
        case UpdateStage::Verifying: return "Checking image";
        case UpdateStage::Rebooting: return "Restarting";
        case UpdateStage::RefusedOlder: return "Refused older";
        case UpdateStage::Failed: return "Failed will retry";
        case UpdateStage::RollingBack: return "Rolling back";
    }
    return "?";
}

Sheet home(const StationSnapshot& snapshot) {
    Sheet sheet;
    sheet.row("skyPost");
    if (snapshot.station.activated) {
        sheet.row("Deck ").hex(snapshot.station.address & settings::kSerialMask, 4);
    } else {
        sheet.row("Deck ----");
    }
    sheet.divide();
    add_status(sheet, snapshot);
    sheet.divide();
    add_supply(sheet, snapshot.power);
    add_fix(sheet, snapshot.gnss);
    sheet.row(snapshot.gnss.pps_locked ? "PPS ok" : "PPS no");
    add_signal(sheet, snapshot.feed);
    sheet.row(snapshot.feed.connected() ? "Feed ok" : "Feed no");
    sheet.divide();
    if (snapshot.relay.radio_healthy) {
        sheet.row().number(snapshot.relay.packets_per_min).text("/min");
    } else {
        sheet.row("Radio bad");
    }
    add_airtime(sheet, snapshot.relay.airtime_permille);
    return sheet;
}

Sheet qnh(const StationSnapshot& snapshot) {
    const BaroState& baro = snapshot.baro;
    const GnssState& gnss = snapshot.gnss;
    Sheet sheet;
    sheet.title("QNH");
    std::optional<uint32_t> local_deci_hpa{};
    if (baro.qnh_mpa) {
        local_deci_hpa = wire::divide_rounded<uint32_t>(*baro.qnh_mpa, 10000u);
        Row& headline = sheet.row("QNH ");
        headline.banner = true;
        headline.number(*local_deci_hpa / 10u);
        sheet.row().number(*local_deci_hpa, 2, 1).text(" hPa");
    } else {
        sheet.row("QNH ----");
        if (!baro.seen) {
            sheet.row("No baro");
        } else if (!baro.fresh) {
            sheet.row("Baro stale");
        } else if (!gnss.altitude_msl_mm) {
            sheet.row("No 3D alt");
        } else {
            sheet.row("Out range");
        }
    }
    if (baro.metar.fresh) {
        sheet.row(baro.metar.icao).text(" ").number(baro.metar.qnh_hpa);
        if (local_deci_hpa) {
            const int32_t diff_deci_hpa =
                std::clamp(static_cast<int32_t>(*local_deci_hpa) -
                               static_cast<int32_t>(baro.metar.qnh_hpa) * 10,
                           -999, 999);
            sheet.row("Diff ").signed_number(diff_deci_hpa, 2, 1, true);
        } else {
            const uint32_t km = std::min<uint32_t>(baro.metar.distance_km, 999u);
            sheet.row(baro.metar.icao).text(" ").number(km).text("km");
        }
    } else {
        sheet.row("METAR --");
        sheet.row("Diff --");
    }
    sheet.divide();
    add_metric(sheet, "QFE ", baro.fresh, [&](Row& row) {
        row.number(
            std::min<uint32_t>(wire::divide_rounded<uint32_t>(baro.pressure_mpa, 10000u), 99999u),
            2, 1);
    });
    add_metric(sheet, "PA ", baro.pressure_altitude_m.has_value(),
               [&](Row& row) { row.signed_number(*baro.pressure_altitude_m).text("m"); });
    add_metric(sheet, "T ", baro.temperature_dc.has_value(),
               [&](Row& row) { row.signed_number(*baro.temperature_dc, 2, 1).text(" C"); });
    sheet.divide();
    add_metric(sheet, "MSL ", gnss.altitude_msl_mm.has_value(), [&](Row& row) {
        const int32_t msl_m = static_cast<int32_t>(
            wire::divide_rounded<int64_t>(*gnss.altitude_msl_mm, int64_t{kMillimetresPerMetre}));
        row.signed_number(msl_m).text("m");
    });
    add_metric(sheet, "HAE ", gnss.position.has_value(),
               [&](Row& row) { row.signed_number(gnss.position->altitude_m).text("m"); });
    add_metric(sheet, "Geo ", gnss.position || gnss.altitude_msl_mm, [&](Row& row) {
        row.signed_number(gnss.geoid_separation_m, 1, 0, true).text("m");
        if (!gnss.geoid_measured) row.text("?");
    });
    add_fix(sheet, gnss);
    add_metric(sheet, "VDOP ", gnss.vdop_e2 > 0, [&](Row& row) {
        row.number(std::min<uint32_t>(wire::divide_rounded<uint32_t>(gnss.vdop_e2, 10u), 999u), 2,
                   1);
    });
    return sheet;
}

Sheet power(const StationSnapshot& snapshot) {
    const PowerState& power = snapshot.power;
    Sheet sheet;
    sheet.title("POWER");
    add_supply(sheet, power);
    sheet.row("Cell ").number(power.battery_mv / 10u, 3, 2).text("V");
    add_charge(sheet, power);
    sheet.divide();
    sheet.row("Box");
    if (power.box_temperature_dc) {
        sheet.row().signed_number(*power.box_temperature_dc, 2, 1).text(" C");
    } else {
        sheet.row("no temp");
    }
    sheet.divide();
    sheet.row("Cell lasts");
    if (power.hours_left) {
        sheet.row().number(*power.hours_left).text(" h");
    } else {
        sheet.row("--");
    }
    return sheet;
}

Sheet network(const StationSnapshot& snapshot) {
    const FeedState& feed = snapshot.feed;
    Sheet sheet;
    sheet.title("NETWORK");
    sheet.letters(feed.wifi.ssid[0] != '\0' ? feed.wifi.ssid : "No WiFi");
    add_signal(sheet, feed);
    if (feed.wifi_connected()) {
        const uint32_t ip = feed.wifi.ip_v4;
        sheet.row().number(ip >> 24 & 0xFFu).text(".").number(ip >> 16 & 0xFFu).text(".");
        sheet.row().number(ip >> 8 & 0xFFu).text(".").number(ip & 0xFFu);
    }
    sheet.divide();
    if (reads_ogn(feed.source)) sheet.row(feed.ogn_connected ? "OGN ok" : "OGN no");
    if (reads_adsbfi(feed.source)) sheet.row(feed.adsbfi_connected ? "adsb.fi ok" : "adsb.fi no");
    sheet.row("In ").number(feed.aircraft_per_min).text("/m");
    sheet.divide();
    sheet.row("Last error");
    sheet.row(error_text(feed.last_error));
    return sheet;
}

Sheet radio(const StationSnapshot& snapshot) {
    const RelayState& relay = snapshot.relay;
    Sheet sheet;
    sheet.title("RADIO");
    if (relay.mode == uplink::RelayMode::Wide) {
        sheet.banner("WIDE");
    } else {
        sheet.row("NORMAL");
    }
    if (!relay.radio_healthy) sheet.row("Radio bad");
    sheet.row("ERP");
    sheet.row().signed_number(wire::divide_rounded(relay.erp_centi_dbm, 10), 2, 1).text(" dBm");
    sheet.row("Pin ").signed_number(relay.conducted_dbm).text("dBm");
    sheet.divide();
    sheet.row()
        .number(wire::divide_rounded<uint32_t>(relay.packets_per_min, 6), 2, 1)
        .text("/s sent");
    sheet.row("Deferred");
    sheet.row().number(relay.deferrals);
    sheet.divide();
    add_metric(sheet, "Age ", relay.median_age_ms.has_value(), [&](Row& row) {
        row.number(static_cast<uint32_t>(wire::divide_rounded(*relay.median_age_ms, 100)), 2, 1)
            .text("s");
    });
    if (snapshot.station.activated) {
        sheet.row("ID ").hex(snapshot.station.address, 6);
    } else {
        sheet.row("ID ------");
    }
    return sheet;
}

Sheet station(const StationSnapshot& snapshot) {
    const StationState& station = snapshot.station;
    Sheet sheet;
    sheet.title("STATION");
    sheet.name(station.name[0] != '\0' ? station.name : "No name", kNameRows);
    add_version(sheet, station.version);
    sheet.row(station.production_key ? "prod key" : "dev key");
    sheet.divide();
    add_duration(sheet.row("Up "), station.uptime_s);
    sheet.row("Reset");
    sheet.words(power::to_string(station.reset_reason));
    sheet.divide();
    if (!snapshot.list.loaded) {
        sheet.row("List none");
        return sheet;
    }
    sheet.row(snapshot.list.fresh ? "List ok" : "List old");
    add_date(sheet, snapshot.list.generated_utc_s);
    return sheet;
}

Sheet update(const StationSnapshot& snapshot) {
    const UpdateState& update = snapshot.update;
    Sheet sheet;
    sheet.title("UPDATE");
    sheet.row("Runs");
    add_version(sheet, snapshot.station.version);
    sheet.row(update.confirmed ? "Confirmed" : "Not proven");
    sheet.divide();
    if (update.offered) {
        sheet.row("Offer");
        add_version(sheet, *update.offered);
    } else {
        sheet.row("Offer none");
    }
    sheet.words(stage_text(update.stage));
    if (update.stage == UpdateStage::Downloading)
        sheet.row().number(update.progress_percent).text("%");
    sheet.divide();
    sheet.row("Checked");
    if (update.checked_s_ago) {
        add_duration(sheet.row(), *update.checked_s_ago);
    } else {
        sheet.row("never");
    }
    return sheet;
}

Sheet prompt_sheet(PromptKind kind, const char* detail) {
    Sheet sheet;
    sheet.banner("CONFIRM");
    sheet.divide();
    switch (kind) {
        case PromptKind::Settings: sheet.row("Settings"); break;
        case PromptKind::Register: sheet.row("Activate"); break;
        case PromptKind::Update: sheet.row("Update"); break;
        case PromptKind::None: break;
    }
    if (detail != nullptr && detail[0] != '\0') sheet.name(detail, 4);
    sheet.divide();
    sheet.row("Press: ok");
    sheet.row("Hold: no");
    return sheet;
}

Sheet compose(Page page, const StationSnapshot& snapshot) {
    if (snapshot.prompt != PromptKind::None)
        return prompt_sheet(snapshot.prompt, snapshot.prompt_detail);
    switch (page) {
        case Page::Home: return home(snapshot);
        case Page::Qnh: return qnh(snapshot);
        case Page::Power: return power(snapshot);
        case Page::Network: return network(snapshot);
        case Page::Radio: return radio(snapshot);
        case Page::Station: return station(snapshot);
        case Page::Update: return update(snapshot);
    }
    return home(snapshot);
}

}

RowsUsed render(ui::Canvas& canvas, Page page, const StationSnapshot& snapshot) {
    const Sheet sheet = compose(page, snapshot);
    const RowsUsed used = sheet.used();
    const Upright upright = Upright::of(canvas.width(), canvas.height());
    const int inset = (upright.row_height - ui::kCharacterHeight * upright.scale) / 2;
    int top = 0;
    canvas.clear();
    for (int i = 0; i < used.rows; i++) {
        const Row& row = sheet.at(i);
        if (row.banner) canvas.rectangle(0, top, canvas.width(), upright.row_height, true, true);
        canvas.draw_text(upright.left, top + inset, row.characters, !row.banner, upright.scale);
        top += upright.row_height;
        if (!row.divided) continue;
        canvas.horizontal_line(0, top + upright.divider_height / 2, canvas.width(), true);
        top += upright.divider_height;
    }
    return used;
}

}
