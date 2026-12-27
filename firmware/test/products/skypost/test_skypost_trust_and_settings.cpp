#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "core/comms/install_trust.h"
#include "core/comms/link_sessions.h"
#include "core/comms/trusted_browsers.h"
#include "core/crypto/ed25519.h"
#include "core/dfu/image.h"
#include "core/settings/blob.h"
#include "doctest/doctest.h"
#include "products/common/prompt_answer.h"
#include "products/skypost/settings.h"
#include "products/skypost/settings_store.h"
#include "protocols/common/little_endian.h"
#include "test/support/config_frame.h"
#include "test/support/install_trust.h"
#include "test/support/skypost_rig.h"
#include "test/support/trust_browser.h"

using namespace skyblip;

namespace {

constexpr uint16_t kBleSession = 1;
constexpr uint16_t kUsbSession = comms::LinkSessions::kUsbSessionId;
constexpr uint32_t kEspSlot0Bytes = 0x300000;
constexpr uint32_t kEspTrailerPageOffset = kEspSlot0Bytes - comms::kInstallTrustPageBytes;

const crypto::Ed25519::Seed kBrowserSeed{0x51, 1, 2, 3};
const crypto::Ed25519::Seed kOtherBrowserSeed{0x52, 1, 2, 3};
const identity::Nonce kBrowserNonce{11, 12, 13, 14, 15};

std::string id_of(const crypto::Ed25519::Seed& seed) {
    const crypto::Ed25519::PublicKey key = crypto::Ed25519::public_key_of(seed);
    return hex_text(ConstByteSpan(key.data(), comms::BrowserId{}.size()));
}

std::string send_cmd(TBeamRig& rig, uint16_t session_id, const std::string& json) {
    const size_t before = rig.link.sent.size();
    REQUIRE(rig.link.push_rx(link_frame(events::Endpoint::Config, session_id, json.c_str())));
    rig.run_ms(50);
    std::string reply;
    for (size_t i = before; i < rig.link.sent.size(); i++) {
        if (rig.link.sent[i].endpoint != events::Endpoint::Config ||
            rig.link.sent[i].session != session_id)
            continue;
        const std::string text = link_text(rig.link.sent[i].bytes);
        if (text.rfind("{\"command\":\"station_status\"", 0) != 0) reply = text;
    }
    return reply;
}

std::string prove_browser(TBeamRig& rig, uint16_t session_id, const crypto::Ed25519::Seed& seed,
                          const std::string& label = "Briefing Desktop") {
    rig.random.queue(kBrowserNonce);
    (void)send_cmd(rig, session_id, "{\"command\":\"browser_challenge\"}");
    return send_cmd(rig, session_id, trust_browser(seed, kBrowserNonce, label));
}

void approve(TBeamRig& rig) {
    rig.rest(common::PromptAnswer::kAnswerSettleMs + 200);
    rig.press();
}

std::vector<uint8_t> esp_slot_with_trust(const std::vector<uint8_t>& trust_record,
                                         uint32_t image_body_bytes, uint32_t& trust_page_out) {
    const std::vector<uint8_t> image = mcuboot_image(kSkypostImageClass, image_body_bytes);
    std::vector<uint8_t> slot(kEspSlot0Bytes, 0xFF);
    std::copy(image.begin(), image.end(), slot.begin());
    for (uint32_t i = 0; i < 64; i++) slot[kEspTrailerPageOffset + i] = static_cast<uint8_t>(0xA5);
    const std::optional<uint32_t> page =
        comms::install_trust_page(static_cast<uint32_t>(image.size()), kEspSlot0Bytes);
    if (page) {
        trust_page_out = *page;
        std::copy(trust_record.begin(), trust_record.end(), slot.begin() + *page);
    } else {
        trust_page_out = kEspTrailerPageOffset;
    }
    return slot;
}

}

TEST_CASE("skypost browsers: Bluetooth enrollment persists across reboot, lists and forgets keys" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);

    REQUIRE(prove_browser(rig, kBleSession, kBrowserSeed) == config_refusal("untrusted"));
    CHECK(send_cmd(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"TRUSTED-1\"}")
              .find("\"reason\":\"confirm\"") != std::string::npos);
    REQUIRE(rig.product.link().prompt() == skypost::PromptKind::Settings);
    approve(rig);
    CHECK(rig.product.link().config().trusted_browsers().count() == 1);

    rig.link.drop_link(kBleSession);
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    CHECK(prove_browser(rig, kBleSession, kBrowserSeed) == config_acknowledgement(true, "trusted"));
    CHECK(send_cmd(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"NO-PRESS\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(std::string(rig.product.settings().station_name) == "NO-PRESS");

    CHECK(send_cmd(rig, kBleSession, "{\"command\":\"browsers\",\"index\":0}") ==
          "{\"command\":\"browser\",\"index\":0,\"count\":1,\"id\":\"" + id_of(kBrowserSeed) +
              "\",\"label\":\"Briefing Desktop\"}");

    TBeamRig rebooted;
    uint8_t browsers_blob[comms::TrustedBrowsers::kBlobBytes];
    size_t browsers_bytes = 0;
    REQUIRE(is_ok(rig.key_value.read(skypost::LinkService::kBrowsersKey, browsers_blob,
                                     sizeof(browsers_blob), browsers_bytes)));
    REQUIRE(is_ok(rebooted.key_value.write(skypost::LinkService::kBrowsersKey, browsers_blob,
                                           browsers_bytes)));
    rebooted.bring_up();
    rebooted.link.raise_link(kBleSession);
    rebooted.run_ms(50);

    CHECK(prove_browser(rebooted, kBleSession, kBrowserSeed) ==
          config_acknowledgement(true, "trusted"));
    CHECK(send_cmd(rebooted, kBleSession,
                   "{\"command\":\"forget_browser\",\"id\":\"" + id_of(kBrowserSeed) + "\"}") ==
          config_acknowledgement(true, "forgotten"));
    CHECK(rebooted.product.link().config().trusted_browsers().count() == 0);
    CHECK(send_cmd(rebooted, kBleSession, "{\"command\":\"browsers\",\"index\":0}") ==
          config_refusal("untrusted"));
}

TEST_CASE(
    "skypost browsers: InstallTrust adopts a safe ESP32-S3 page, erases only that page and "
    "preserves the trailer" *
    doctest::test_suite("main")) {
    const crypto::Ed25519::PublicKey key = crypto::Ed25519::public_key_of(kOtherBrowserSeed);
    const std::vector<uint8_t> record = InstalledSlot::record(key, "Factory Chrome");
    uint32_t trust_page = 0;

    TBeamRig rig;
    rig.dfu.running_slot = esp_slot_with_trust(record, 2500, trust_page);
    REQUIRE(trust_page < kEspTrailerPageOffset);
    REQUIRE(trust_page % comms::kInstallTrustPageBytes == 0);
    const std::vector<uint8_t> trailer_before(rig.dfu.running_slot.begin() + kEspTrailerPageOffset,
                                              rig.dfu.running_slot.end());

    rig.key_value.refuse_writes = true;
    rig.bring_up();
    CHECK(rig.product.link().config().trusted_browsers().count() == 1);
    CHECK(rig.dfu.page_erases == 0);

    rig.key_value.refuse_writes = false;
    rig.run_ms(50);
    CHECK(rig.dfu.page_erases == 1);
    CHECK(rig.dfu.running_slot[trust_page] == 0xFF);
    CHECK(std::equal(trailer_before.begin(), trailer_before.end(),
                     rig.dfu.running_slot.begin() + kEspTrailerPageOffset));

    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    CHECK(prove_browser(rig, kBleSession, kOtherBrowserSeed) ==
          config_acknowledgement(true, "trusted"));
    CHECK(send_cmd(rig, kBleSession,
                   "{\"command\":\"forget_browser\",\"id\":\"" + id_of(kOtherBrowserSeed) +
                       "\"}") == config_acknowledgement(true, "forgotten"));

    TBeamRig rebooted;
    rebooted.dfu.running_slot = rig.dfu.running_slot;
    uint8_t browsers_blob[comms::TrustedBrowsers::kBlobBytes];
    size_t browsers_bytes = 0;
    REQUIRE(is_ok(rig.key_value.read(skypost::LinkService::kBrowsersKey, browsers_blob,
                                     sizeof(browsers_blob), browsers_bytes)));
    REQUIRE(is_ok(rebooted.key_value.write(skypost::LinkService::kBrowsersKey, browsers_blob,
                                           browsers_bytes)));
    rebooted.bring_up();
    CHECK(rebooted.product.link().config().trusted_browsers().count() == 0);
    CHECK(rebooted.dfu.page_erases == 0);
}

TEST_CASE(
    "skypost browsers: InstallTrust refuses an image that leaves no safe page before ESP32-S3 "
    "trailer 0x31f000" *
    doctest::test_suite("main")) {
    const crypto::Ed25519::PublicKey key = crypto::Ed25519::public_key_of(kOtherBrowserSeed);
    const std::vector<uint8_t> record = InstalledSlot::record(key, "Trailer Edge");
    uint32_t unused_page = 0;

    TBeamRig rig;
    rig.dfu.running_slot = esp_slot_with_trust(
        record, kEspSlot0Bytes - comms::kInstallTrustPageBytes - 1024, unused_page);
    std::copy(record.begin(), record.end(), rig.dfu.running_slot.begin() + kEspTrailerPageOffset);
    const std::vector<uint8_t> trailer_before(rig.dfu.running_slot.begin() + kEspTrailerPageOffset,
                                              rig.dfu.running_slot.end());

    rig.bring_up();
    CHECK(rig.product.link().config().trusted_browsers().count() == 0);
    CHECK(rig.dfu.page_erases == 0);
    CHECK(std::equal(trailer_before.begin(), trailer_before.end(),
                     rig.dfu.running_slot.begin() + kEspTrailerPageOffset));
}

TEST_CASE("skypost link: airborne-only commands and recovery remain unknown_command on skyPost") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    for (const char* cmd :
         {"{\"command\":\"recovery\"}", "{\"command\":\"power_off\"}",
          "{\"command\":\"gnss_cold_start\"}", "{\"command\":\"diagnostics\"}",
          "{\"command\":\"timing\"}", "{\"command\":\"flash\"}", "{\"command\":\"radio\"}",
          "{\"command\":\"capture\",\"profile\":1}", "{\"command\":\"pair\",\"tag\":16170}",
          "{\"command\":\"aircraft_list\",\"index\":0}"}) {
        CAPTURE(cmd);
        CHECK(send_cmd(rig, kUsbSession, cmd) == config_refusal("unknown_command"));
        CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    }
}

TEST_CASE("skypost settings: CRC32 blob round-trips and detects single-bit corruption" *
          doctest::test_suite("main")) {
    skypost::Settings original{};
    std::strcpy(original.wifi_ssid, "Airfield-24");
    std::strcpy(original.wifi_passphrase, "soaring-secret");
    std::strcpy(original.station_name, "LFBD-DECK");
    original.relay_mode = uplink::RelayMode::Wide;
    original.feed_source = skypost::FeedSource::Both;
    std::strcpy(original.ogn_host, "aprs2.glidernet.org");
    original.ogn_port = 15580;
    std::strcpy(original.adsbfi_host, "feed.example.org");
    original.adsbfi_port = 8443;
    original.antenna_gain_centi_dbd = 650;
    original.cable_loss_centi_db = 125;

    uint8_t blob[skypost::kSettingsBlobBytes]{};
    REQUIRE(skypost::to_blob(original, blob, sizeof(blob)) == sizeof(blob));
    CHECK(settings::sealed(blob, sizeof(blob)));
    CHECK(settings::blob_version(blob) == skypost::kBlobVersion);

    skypost::Settings decoded{};
    REQUIRE(skypost::from_blob(blob, sizeof(blob), decoded) == Status::Ok);
    CHECK(std::string(decoded.wifi_ssid) == "Airfield-24");
    CHECK(std::string(decoded.wifi_passphrase) == "soaring-secret");
    CHECK(std::string(decoded.station_name) == "LFBD-DECK");
    CHECK(decoded.relay_mode == uplink::RelayMode::Wide);
    CHECK(decoded.feed_source == skypost::FeedSource::Both);
    CHECK(std::string(decoded.ogn_host) == "aprs2.glidernet.org");
    CHECK(decoded.ogn_port == 15580);
    CHECK(std::string(decoded.adsbfi_host) == "feed.example.org");
    CHECK(decoded.adsbfi_port == 8443);
    CHECK(decoded.antenna_gain_centi_dbd == 650);
    CHECK(decoded.cable_loss_centi_db == 125);

    blob[42] ^= 0x01;
    CHECK(skypost::from_blob(blob, sizeof(blob), decoded) == Status::Crc);
}

TEST_CASE(
    "skypost settings: legacy SKPS v2 migrates atomically to CRC32 settings and removes the old "
    "key" *
    doctest::test_suite("main")) {
    skypost::Settings legacy{};
    std::strcpy(legacy.wifi_ssid, "LegacyNet");
    std::strcpy(legacy.wifi_passphrase, "oldpass123");
    std::strcpy(legacy.station_name, "OLD-DECK");
    legacy.feed_source = skypost::FeedSource::Both;
    legacy.antenna_gain_centi_dbd = 420;

    uint8_t legacy_blob[skypost::kLegacySettingsBlobBytes]{};
    REQUIRE(skypost::to_legacy_v2_blob(legacy, legacy_blob, sizeof(legacy_blob)) ==
            sizeof(legacy_blob));

    TBeamRig interrupted;
    interrupted.wifi.accepted_passphrase = "oldpass123";
    REQUIRE(is_ok(interrupted.key_value.write(skypost::LinkService::kLegacySettingsKey, legacy_blob,
                                              sizeof(legacy_blob))));
    interrupted.key_value.refuse_writes = true;
    interrupted.boot();
    CHECK(std::string(interrupted.product.settings().wifi_ssid) == "LegacyNet");
    CHECK(std::string(interrupted.product.settings().station_name) == "OLD-DECK");
    uint8_t probe[skypost::kSettingsBlobBytes]{};
    size_t probe_bytes = 0;
    CHECK(is_ok(interrupted.key_value.read(skypost::LinkService::kLegacySettingsKey, probe,
                                           sizeof(probe), probe_bytes)));
    CHECK(interrupted.key_value.read(skypost::LinkService::kSettingsKey, probe, sizeof(probe),
                                     probe_bytes) == Status::NotFound);

    TBeamRig migrated;
    migrated.wifi.accepted_passphrase = "oldpass123";
    REQUIRE(is_ok(migrated.key_value.write(skypost::LinkService::kLegacySettingsKey, legacy_blob,
                                           sizeof(legacy_blob))));
    migrated.boot();
    CHECK(std::string(migrated.product.settings().wifi_ssid) == "LegacyNet");
    CHECK(std::string(migrated.product.settings().wifi_passphrase) == "oldpass123");
    CHECK(std::string(migrated.product.settings().station_name) == "OLD-DECK");
    CHECK(migrated.product.settings().feed_source == skypost::FeedSource::Both);
    CHECK(migrated.product.settings().antenna_gain_centi_dbd == 420);
    CHECK(migrated.product.link().settings_fallback() == settings::Fallback::None);

    CHECK(migrated.key_value.read(skypost::LinkService::kLegacySettingsKey, probe, sizeof(probe),
                                  probe_bytes) == Status::NotFound);
    REQUIRE(is_ok(migrated.key_value.read(skypost::LinkService::kSettingsKey, probe, sizeof(probe),
                                          probe_bytes)));
    CHECK(settings::sealed(probe, probe_bytes));
    CHECK(settings::blob_version(probe) == skypost::kBlobVersion);
}

TEST_CASE(
    "skypost settings: a trial image keeps legacy skypost_cfg until confirmed so rollback retains "
    "Wi-Fi settings" *
    doctest::test_suite("main")) {
    skypost::Settings legacy{};
    std::strcpy(legacy.wifi_ssid, "TrialNet");
    std::strcpy(legacy.wifi_passphrase, "rollbacksafe9");
    std::strcpy(legacy.station_name, "TRIAL-DECK");

    uint8_t legacy_blob[skypost::kLegacySettingsBlobBytes]{};
    REQUIRE(skypost::to_legacy_v2_blob(legacy, legacy_blob, sizeof(legacy_blob)) ==
            sizeof(legacy_blob));

    TBeamRig trial;
    trial.dfu.image_confirmed = false;
    trial.pps = false;
    trial.wifi.accepted_passphrase = "rollbacksafe9";
    REQUIRE(is_ok(trial.key_value.write(skypost::LinkService::kLegacySettingsKey, legacy_blob,
                                        sizeof(legacy_blob))));
    trial.bring_up();
    REQUIRE_FALSE(trial.snapshot().update.confirmed);
    CHECK(std::string(trial.product.settings().wifi_ssid) == "TrialNet");
    CHECK(std::string(trial.product.settings().wifi_passphrase) == "rollbacksafe9");

    trial.link.raise_usb_link();
    trial.run_ms(50);
    CHECK(send_cmd(trial, kUsbSession, "{\"command\":\"set\",\"station_name\":\"ON-TRIAL\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(std::string(trial.product.settings().station_name) == "ON-TRIAL");

    uint8_t probe[skypost::kSettingsBlobBytes]{};
    size_t probe_bytes = 0;
    CHECK(trial.key_value.read(skypost::LinkService::kSettingsKey, probe, sizeof(probe),
                               probe_bytes) == Status::NotFound);
    REQUIRE(is_ok(trial.key_value.read(skypost::LinkService::kLegacySettingsKey, probe,
                                       sizeof(probe), probe_bytes)));
    skypost::Settings rollback_read{};
    REQUIRE(skypost::from_legacy_blob(probe, probe_bytes, rollback_read));
    CHECK(std::string(rollback_read.wifi_ssid) == "TrialNet");
    CHECK(std::string(rollback_read.wifi_passphrase) == "rollbacksafe9");
    CHECK(std::string(rollback_read.station_name) == "ON-TRIAL");

    skypost::Settings edited_on_old{};
    std::strcpy(edited_on_old.wifi_ssid, "EditedOnOld");
    std::strcpy(edited_on_old.wifi_passphrase, "freshpass42");
    std::strcpy(edited_on_old.station_name, "EDITED-DECK");
    uint8_t edited_blob[skypost::kLegacySettingsBlobBytes]{};
    REQUIRE(skypost::to_legacy_v2_blob(edited_on_old, edited_blob, sizeof(edited_blob)) ==
            sizeof(edited_blob));

    REQUIRE(is_ok(trial.key_value.write(skypost::LinkService::kLegacySettingsKey, edited_blob,
                                        sizeof(edited_blob))));
    TBeamRig reupgraded;
    reupgraded.dfu.image_confirmed = false;
    reupgraded.pps = false;
    reupgraded.wifi.accepted_passphrase = "freshpass42";
    reupgraded.key_value = trial.key_value;
    reupgraded.bring_up();
    CHECK(std::string(reupgraded.product.settings().wifi_ssid) == "EditedOnOld");
    CHECK(std::string(reupgraded.product.settings().wifi_passphrase) == "freshpass42");
    CHECK(std::string(reupgraded.product.settings().station_name) == "EDITED-DECK");

    reupgraded.pps = true;
    reupgraded.seconds(3);
    REQUIRE(reupgraded.snapshot().update.confirmed);
    CHECK(reupgraded.key_value.read(skypost::LinkService::kLegacySettingsKey, probe, sizeof(probe),
                                    probe_bytes) == Status::NotFound);
    REQUIRE(is_ok(reupgraded.key_value.read(skypost::LinkService::kSettingsKey, probe,
                                            sizeof(probe), probe_bytes)));
    CHECK(settings::sealed(probe, probe_bytes));
    skypost::Settings confirmed_read{};
    REQUIRE(skypost::from_blob(probe, probe_bytes, confirmed_read) == Status::Ok);
    CHECK(std::string(confirmed_read.wifi_ssid) == "EditedOnOld");
}

TEST_CASE(
    "skypost settings: CRC corruption rolls back to prior copy and reports fallback on link-up" *
    doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    CHECK(send_cmd(rig, kUsbSession, "{\"command\":\"set\",\"station_name\":\"FIRST-GOOD\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(send_cmd(rig, kUsbSession, "{\"command\":\"set\",\"station_name\":\"SECOND-GOOD\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");

    uint8_t primary[skypost::kSettingsBlobBytes]{};
    uint8_t prior[skypost::kSettingsBlobBytes]{};
    size_t primary_bytes = 0;
    size_t prior_bytes = 0;
    REQUIRE(is_ok(rig.key_value.read(skypost::LinkService::kSettingsKey, primary, sizeof(primary),
                                     primary_bytes)));
    REQUIRE(is_ok(rig.key_value.read(skypost::LinkService::kPriorSettingsKey, prior, sizeof(prior),
                                     prior_bytes)));

    primary[20] ^= 0xFF;

    TBeamRig rolled_back;
    REQUIRE(is_ok(
        rolled_back.key_value.write(skypost::LinkService::kSettingsKey, primary, primary_bytes)));
    REQUIRE(is_ok(
        rolled_back.key_value.write(skypost::LinkService::kPriorSettingsKey, prior, prior_bytes)));
    rolled_back.boot();
    CHECK(std::string(rolled_back.product.settings().station_name) == "FIRST-GOOD");
    CHECK(rolled_back.product.link().settings_fallback() == settings::Fallback::Prior);

    rolled_back.link.raise_link(kBleSession);
    rolled_back.run_ms(50);
    const std::string pushed = link_text(rolled_back.link.last_to(kBleSession));
    CHECK(pushed.find("\"command\":\"update\"") != std::string::npos);
    CHECK(pushed.find("\"settings\":\"prior\"") != std::string::npos);

    prior[20] ^= 0xFF;
    TBeamRig defaulted;
    defaulted.settings = skypost::Settings{};
    REQUIRE(is_ok(
        defaulted.key_value.write(skypost::LinkService::kSettingsKey, primary, primary_bytes)));
    REQUIRE(is_ok(
        defaulted.key_value.write(skypost::LinkService::kPriorSettingsKey, prior, prior_bytes)));
    defaulted.boot();
    CHECK(std::string(defaulted.product.settings().station_name).empty());
    CHECK(defaulted.product.link().settings_fallback() == settings::Fallback::Defaults);
}
