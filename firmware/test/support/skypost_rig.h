#ifndef SKYBLIP_TEST_SUPPORT_SKYPOST_RIG_H
#define SKYBLIP_TEST_SUPPORT_SKYPOST_RIG_H

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "boards/lilygo/t_beam_supreme/glass.h"
#include "boards/lilygo/t_beam_supreme/profile.h"
#include "core/crypto/ed25519.h"
#include "core/dfu/image.h"
#include "core/util/sha256.h"
#include "hardware/parts/sh1106/model.h"
#include "hardware/parts/sh1106/sh1106.h"
#include "hardware/parts/sx1262/model.h"
#include "hardware/platform/host/platform.h"
#include "hardware/platform/host/power_manager.h"
#include "hardware/platform/host/station_network.h"
#include "products/skypost/product.h"
#include "protocols/common/little_endian.h"
#include "test/support/dfu_tlv.h"
#include "test/support/timed_fix.h"

namespace skyblip {

inline constexpr uint16_t kStationSerial = 0x0012;
inline constexpr const char* kStationSsid = "Clubhouse";
inline constexpr const char* kStationPassphrase = "gliders2026";
inline constexpr dfu::ImageClass kSkypostImageClass{0x05, 0x45, 0xac, 0x4c, 0x7b, 0xfa, 0x52, 0x92,
                                                    0xa1, 0xb3, 0xe0, 0x69, 0x0e, 0xc4, 0x9d, 0xda};

inline std::vector<uint8_t> mcuboot_image(const dfu::ImageClass& image_class,
                                          size_t body_bytes = 2500) {
    std::vector<uint8_t> protected_entries;
    put_tlv(protected_entries, 0x75, image_class.data(), image_class.size());
    const std::vector<uint8_t> guarded = tlv_area(0x6908, protected_entries);
    std::vector<uint8_t> out(dfu::kImageHeaderBytes, 0);
    wire::put_uint32(out.data(), 0x96f3b83d);
    wire::put_uint16(out.data() + 8, dfu::kImageHeaderBytes);
    wire::put_uint16(out.data() + 10, static_cast<uint16_t>(guarded.size()));
    wire::put_uint32(out.data() + 12, static_cast<uint32_t>(body_bytes));
    for (size_t i = 0; i < body_bytes; i++) out.push_back(static_cast<uint8_t>(i * 31 + i / 251));
    out.insert(out.end(), guarded.begin(), guarded.end());
    std::vector<uint8_t> signature;
    put_tlv(signature, 0x10, 0xaa, 32);
    const std::vector<uint8_t> unprotected = tlv_area(0x6907, signature);
    out.insert(out.end(), unprotected.begin(), unprotected.end());
    return out;
}

inline std::vector<uint8_t> signed_not_tracked_list(uint32_t generated_utc_s,
                                                    const std::vector<uint32_t>& entries) {
    std::vector<uint8_t> blob{'S', 'K', 'P', 'N', 1, 0, 0, 0};
    const auto put = [&blob](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; i++) blob.push_back(static_cast<uint8_t>(value >> (8 * i)));
    };
    put(generated_utc_s, 4);
    put(static_cast<uint32_t>(entries.size()), 2);
    put(0, 2);
    for (const uint32_t entry : entries) put(entry, 4);
    const crypto::Ed25519::Signature signature =
        crypto::Ed25519::sign(platform::host::Identity::kTestServerSeed, blob);
    blob.insert(blob.end(), signature.begin(), signature.end());
    return blob;
}

struct Restamp {
    uint32_t utc_s;
    int32_t latitude_1e7;
    int32_t longitude_1e7;
};

inline std::string restamped(const std::string& captured, const Restamp& to) {
    const auto minutes = [](int32_t degrees_1e7, int degree_digits, char hemisphere, char& third) {
        const int64_t thousandths = (int64_t{std::abs(degrees_1e7)} * 60 + 5000) / 10000;
        const int degrees = static_cast<int>(thousandths / 60000);
        const int rest = static_cast<int>(thousandths % 60000);
        third = static_cast<char>('0' + rest % 10);
        char text[24];
        std::snprintf(text, sizeof(text), "%0*d%02d.%02d%c", degree_digits, degrees, rest / 1000,
                      rest / 10 % 100, hemisphere);
        return std::string(text);
    };
    char third_latitude = '0';
    char third_longitude = '0';
    const std::string latitude =
        minutes(to.latitude_1e7, 2, to.latitude_1e7 < 0 ? 'S' : 'N', third_latitude);
    const std::string longitude =
        minutes(to.longitude_1e7, 3, to.longitude_1e7 < 0 ? 'W' : 'E', third_longitude);
    const unsigned day_s = to.utc_s % 86400;
    char stamp[16];
    std::snprintf(stamp, sizeof(stamp), "%02u%02u%02uh", day_s / 3600, day_s / 60 % 60, day_s % 60);

    std::string line = captured;
    const size_t body = line.find(":/") + 2;
    line.replace(body, 7, stamp);
    line.replace(body + 7, 8, latitude);
    line.replace(body + 16, 9, longitude);
    const size_t digits = line.find("!W");
    line[digits + 2] = third_latitude;
    line[digits + 3] = third_longitude;
    return line;
}

struct AirBurst {
    int phase_ms;
    uint32_t utc_s;
    std::vector<uint8_t> chips;
};

template <class BoardProfile>
struct SkypostRig {
    static constexpr uint32_t kBootMs = 10000;
    static constexpr uint32_t kFixLatencyMs = 100;
    static constexpr uint32_t kServerCommentPeriodS = 20;

    platform::host::Clock clock{};
    platform::host::Random random{};
    platform::host::Watchdog watchdog{};
    platform::host::Dfu dfu{watchdog};
    platform::host::Identity identity{kStationSerial};
    platform::host::FlashRegion staging{16};
    platform::host::KeyValueStore key_value{};
    platform::host::PowerManager power{};
    platform::host::WifiLink wifi{};
    platform::host::FeedTransport ogn{};
    platform::host::FeedTransport adsbfi{};
    platform::host::OtaTransport server{};
    models::Sx1262 chip{};
    parts::Sx1262 radio{chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin};
    skypost::StationBus bus{};
    platform::host::Link link{};
    platform::host::Rf rf{radio, clock, bus.rf};
    models::Sh1106 oled{};
    parts::Sh1106 panel{oled};
    boards::t_beam_supreme::Glass glass{panel};
    skypost::Settings settings{};
    skypost::Product<BoardProfile> product{
        skypost::StationPorts{clock, random, rf, link, power, wifi, ogn, &adsbfi, server, dfu,
                              staging, key_value, &glass, identity},
        bus};

    uint32_t now_ms{kBootMs};
    uint32_t utc_shift_s{0};
    bool gnss_present{true};
    bool pps{true};
    bool fix{true};
    uint8_t fix_mode{3};
    int32_t altitude_msl_mm{0};
    bool altitude_msl_valid{true};
    uint32_t pressure_mpa{101325000};
    std::optional<int16_t> box_temperature_dc{200};
    bool link_answers{true};
    std::vector<AirBurst> on_air{};

    explicit SkypostRig(std::optional<uint16_t> serial = kStationSerial) : identity(serial) {
        std::strcpy(settings.wifi_ssid, kStationSsid);
        std::strcpy(settings.wifi_passphrase, kStationPassphrase);
        wifi.accepted_passphrase = kStationPassphrase;
        dfu.running_version_valid = true;
        dfu.running_image_version = {0, 4, 1, 100};
        dfu.running_slot = mcuboot_image(kSkypostImageClass);
        power.external_power = true;
        server.not_tracked = signed_not_tracked_list(utc_s(), {});
        link.deliver_to(bus);
        (void)panel.begin();
    }

    void mark_ota_trial() {
        dfu.image_confirmed = false;
        const uint8_t marker = 1;
        (void)key_value.write(skypost::UpdateService::kOtaTrialKey, &marker, sizeof(marker));
    }

    void boot() {
        clock.set_milliseconds(now_ms);
        applied = product.apply(settings);
        product.begin(now_ms, power::ResetReason::PowerOn);
    }

    uint32_t utc_s() const { return kBaseUtcS + utc_shift_s + (now_ms - kBootMs) / 1000; }
    int phase_ms() const { return static_cast<int>(now_ms % 1000); }

    void pass() {
        clock.set_milliseconds(now_ms);
        if (phase_ms() == static_cast<int>(kFixLatencyMs)) push_second();
        answer(ogn, ogn_accepted);
        answer(adsbfi, adsbfi_accepted);
        product.run_pass(now_ms, {pps, uint64_t{now_ms / 1000} * 1000000});
        rf.use_antenna(product.settings().antenna_gain_centi_dbd,
                       product.settings().cable_loss_centi_db);
        rf.service(now_ms);
        take_burst();
    }

    void answer(platform::host::FeedTransport& feed, int& accepted) {
        if (!link_answers || accepted == feed.connects) return;
        accepted = feed.connects;
        feed.accept();
    }

    void push_second() {
        if (gnss_present) {
            gnss::GnssSolution solution = timed_fix({.utc_offset_s = utc_s() - kBaseUtcS,
                                                     .sentences = ++sentences,
                                                     .altitude_msl_mm = altitude_msl_mm});
            solution.fix_valid = fix;
            solution.utc_valid = fix;
            solution.altitude_msl_valid = fix && altitude_msl_valid;
            solution.altitude_hae_valid = fix && altitude_msl_valid;
            solution.fix_mode = fix ? fix_mode : 0;
            if (solution.fix_mode < 3) solution.vdop_e2 = 0;
            bus.gnss.push(solution);
        }
        if (box_temperature_dc)
            bus.barometer.push(
                events::BarometerSample{pressure_mpa, now_ms, *box_temperature_dc, true});
        if (now_ms / 1000 % kServerCommentPeriodS == 0) ogn.deliver("# aprsc 2.1.19");
    }

    void take_burst() {
        uint8_t sent[255];
        uint8_t bytes = 0;
        if (!chip.take_tx(sent, bytes)) return;
        on_air.push_back({phase_ms(), utc_s(), {sent, sent + bytes}});
        chip.signal_tx_done();
    }

    static constexpr int kFineFromMs = 190;
    static constexpr int kFineUntilMs = 450;

    void run_ms(uint32_t span_ms) {
        for (const uint32_t end_ms = now_ms + span_ms; now_ms < end_ms;) {
            pass();
            now_ms += phase_ms() >= kFineFromMs && phase_ms() < kFineUntilMs ? 1 : 5;
        }
    }
    void second() { run_ms(1000); }
    void seconds(uint32_t count) { run_ms(count * 1000); }
    void rest(uint32_t span_ms) {
        const uint32_t end_ms = now_ms + span_ms;
        if (now_ms % 100 != 0) run_ms(std::min(span_ms, 100 - now_ms % 100));
        for (; now_ms < end_ms; now_ms += 100) pass();
    }

    void bring_up() {
        boot();
        seconds(3);
    }

    void contact(bool down) {
        bus.input.push(events::ContactEvent{events::Contact::Button, down, now_ms});
        run_ms(100);
    }
    void press() {
        contact(true);
        contact(false);
    }

    std::string glider(uint32_t age_s = 1, int32_t north_1e7 = 100000) const {
        return restamped(kCapturedGlider,
                         {utc_s() - age_s, kFixLatitude1e7 + north_1e7, kFixLongitude1e7});
    }

    void glider_second() {
        ogn.deliver(glider());
        second();
    }

    void offer(const ports::ImageVersion& version, size_t bytes = 5000) {
        const size_t overhead = mcuboot_image(kSkypostImageClass, 0).size();
        const size_t body = bytes > overhead ? bytes - overhead : 0;
        const std::vector<uint8_t> image = mcuboot_image(kSkypostImageClass, body);
        server.offer(version, image);
        server.offered->image_sha256 = Sha256::of(image.data(), image.size());
    }

    const skypost::StationSnapshot& snapshot() const { return product.snapshot(); }

    static constexpr const char* kCapturedGlider =
        "FLRDDF99F>APRS,qAS,EDKA:/083448h5156.01N/00112.51W'096/076/A=001302 !W56! id06DDF99F "
        "-039fpm -0.2rot 6.0dB 0e -3.2kHz gps2x3";

    bool applied{false};
    uint32_t sentences{0};
    int ogn_accepted{0};
    int adsbfi_accepted{0};
};

using TBeamRig = SkypostRig<boards::t_beam_supreme::BoardProfile>;

}

#endif
