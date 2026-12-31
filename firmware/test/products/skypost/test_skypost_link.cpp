#include <algorithm>
#include <cstring>
#include <string>

#include "core/comms/link_registry.h"
#include "core/comms/link_sessions.h"
#include "core/crypto/ed25519.h"
#include "core/identity/messages.h"
#include "core/power/shutdown.h"
#include "core/util/cbor.h"
#include "doctest/doctest.h"
#include "products/common/prompt_answer.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/settings_store.h"
#include "simulator/world/hex.h"
#include "test/support/config_frame.h"
#include "test/support/skypost_rig.h"

using namespace skyblip;

namespace {

constexpr uint16_t kBleSession = 1;
constexpr uint16_t kBlePeerTwo = 2;
constexpr uint16_t kUsbSession = comms::LinkSessions::kUsbSessionId;

const identity::Nonce kUnitNonce{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
const identity::Nonce kServerNonce{21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36};

std::string hex_of(ConstByteSpan bytes) {
    std::string out(bytes.size() * 2, '\0');
    hex::write(bytes, out.data());
    return out;
}

std::string signed_register_json() {
    const crypto::Ed25519::Signature sig =
        crypto::Ed25519::sign(platform::host::Identity::kTestServerSeed,
                              identity::register_message(kUnitNonce, kServerNonce).bytes());
    return "{\"command\":\"register\",\"server_nonce\":\"" +
           hex_of(ConstByteSpan(kServerNonce.data(), kServerNonce.size())) + "\",\"signature\":\"" +
           hex_of(ConstByteSpan(sig.data(), sig.size())) + "\"}";
}

std::string signed_unlock_json(uint16_t serial) {
    const identity::UnlockCode code = platform::host::Identity::unlock_code_for(serial, kUnitNonce);
    return "{\"command\":\"unlock\",\"serial\":" + std::to_string(serial) + ",\"signature\":\"" +
           hex_of(ConstByteSpan(code.signature.data(), code.signature.size())) + "\"}";
}

void send_config(TBeamRig& rig, uint16_t session_id, const std::string& json) {
    REQUIRE(rig.link.push_rx(link_frame(events::Endpoint::Config, session_id, json.c_str())));
    rig.run_ms(50);
}

std::string last_reply(const TBeamRig& rig, uint16_t session_id) {
    const std::string bytes = rig.link.last_to(session_id);
    if (bytes.empty()) return "";
    return link_text(bytes);
}

void settle_prompt(TBeamRig& rig) { rig.rest(common::PromptAnswer::kAnswerSettleMs + 200); }

void hold_cancel(TBeamRig& rig) {
    rig.contact(true);
    rig.rest(power::kLongPressHoldMs + 100);
    rig.contact(false);
}

void reconnect(TBeamRig& rig, uint16_t session_id) {
    rig.link.drop_link(session_id);
    rig.link.raise_link(session_id);
    rig.run_ms(50);
}

constexpr const char* kDfuRequest = "{\"command\":\"dfu\",\"version\":\"0.5.0+200\"}";
constexpr ports::ImageVersion kRequested{0, 5, 0, 200};
constexpr ports::ImageVersion kOffered{0, 5, 0, 120};
constexpr uint32_t kStageCeilingMs = 3600000;
constexpr size_t kLongImageBytes = 60000;
constexpr int kStalled = 1000000;

void rest_until(TBeamRig& rig, skypost::UpdateStage stage) {
    for (uint32_t waited = 0; waited < kStageCeilingMs; waited += 100) {
        if (rig.snapshot().update.stage == stage) return;
        rig.rest(100);
    }
    REQUIRE(rig.snapshot().update.stage == stage);
}

void ask_for_dfu(TBeamRig& rig) {
    send_config(rig, kBleSession, kDfuRequest);
    REQUIRE(last_reply(rig, kBleSession).find("\"reason\":\"confirm_dfu\"") != std::string::npos);
    REQUIRE(rig.product.link().prompt() == skypost::PromptKind::Update);
}

void approve(TBeamRig& rig) {
    settle_prompt(rig);
    rig.press();
}

void finish_upload(TBeamRig& rig, const ports::ImageVersion& version) {
    rig.dfu.staged_version_valid = true;
    rig.dfu.staged_image_version = version;
    rig.dfu.finished_upload = true;
}

void bring_up_with_wifi_about_to_start(TBeamRig& rig) {
    rig.offer(kOffered);
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    while (rig.snapshot().relay.idle_ms < skypost::UpdateService::kIdleBeforeInstallMs - 5000)
        rig.rest(100);
    REQUIRE(rig.snapshot().update.stage == skypost::UpdateStage::Waiting);
    REQUIRE(rig.staging.erases == 0);
}

}

TEST_CASE("skypost link: advertises unactivated and activated Bluetooth names") {
    TBeamRig unactivated(std::nullopt);
    unactivated.boot();
    CHECK(unactivated.link.advertised == "activate 3F2A skyPost");

    TBeamRig activated(kStationSerial);
    activated.boot();
    CHECK(activated.link.advertised == "skyPost Deck 000012");
}

TEST_CASE("skypost link: identity answers over Bluetooth and USB even when claimed") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    CHECK(last_reply(rig, kBleSession).find("\"command\":\"config\"") != std::string::npos);

    send_config(rig, kUsbSession, "{\"command\":\"identity\"}");
    const std::string id_reply = last_reply(rig, kUsbSession);
    CHECK(id_reply.find("\"command\":\"identity\"") != std::string::npos);
    CHECK(id_reply.find("\"product\":\"skypost\"") != std::string::npos);
    CHECK(id_reply.find("\"variant\":\"deck\"") != std::string::npos);
    CHECK(id_reply.find("\"usb_link\":true") != std::string::npos);

    send_config(rig, kUsbSession, "{\"command\":\"get\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"claimed\"") != std::string::npos);
}

TEST_CASE("skypost link: get never exposes wifi_passphrase and USB set persists across reboot") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kUsbSession, "{\"command\":\"get\"}");
    const std::string initial = last_reply(rig, kUsbSession);
    CHECK(initial.find("\"wifi_ssid\":\"Clubhouse\"") != std::string::npos);
    CHECK(initial.find("wifi_passphrase") == std::string::npos);
    CHECK(initial.find("gliders2026") == std::string::npos);

    rig.wifi.accepted_passphrase = "newsecret99";
    send_config(rig, kUsbSession,
                "{\"command\":\"set\",\"station_name\":\"LFBD-MAST\",\"wifi_ssid\":\"Hangar\","
                "\"wifi_passphrase\":\"newsecret99\",\"relay_mode\":\"wide\","
                "\"feed_source\":\"both\",\"ogn_host\":\"aprs2.glidernet.org\",\"ogn_port\":14580,"
                "\"adsbfi_host\":\"adsb.example\",\"adsbfi_port\":8443,"
                "\"antenna_gain_centi_dbd\":500,\"cable_loss_centi_db\":120}");
    CHECK(last_reply(rig, kUsbSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(std::string(rig.product.settings().station_name) == "LFBD-MAST");
    CHECK(std::string(rig.product.settings().wifi_ssid) == "Hangar");
    CHECK(std::string(rig.product.settings().wifi_passphrase) == "newsecret99");
    CHECK(rig.product.settings().relay_mode == uplink::RelayMode::Wide);
    CHECK(rig.product.settings().feed_source == skypost::FeedSource::Both);
    CHECK(rig.product.settings().ogn_port == 14580);
    CHECK(rig.product.settings().adsbfi_port == 8443);
    CHECK(rig.product.settings().antenna_gain_centi_dbd == 500);
    CHECK(rig.product.settings().cable_loss_centi_db == 120);

    send_config(rig, kUsbSession, "{\"command\":\"set\",\"station_name\":\"EDKA-ROOF\"}");
    CHECK(last_reply(rig, kUsbSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(std::string(rig.product.settings().wifi_passphrase) == "newsecret99");

    TBeamRig rebooted;
    uint8_t blob[skypost::kSettingsBlobBytes];
    size_t blob_bytes = 0;
    REQUIRE(is_ok(
        rig.key_value.read(skypost::LinkService::kSettingsKey, blob, sizeof(blob), blob_bytes)));
    REQUIRE(is_ok(rebooted.key_value.write(skypost::LinkService::kSettingsKey, blob, blob_bytes)));
    rebooted.wifi.accepted_passphrase = "newsecret99";
    rebooted.boot();
    CHECK(std::string(rebooted.product.settings().station_name) == "EDKA-ROOF");
    CHECK(std::string(rebooted.product.settings().wifi_ssid) == "Hangar");
    CHECK(std::string(rebooted.product.settings().wifi_passphrase) == "newsecret99");
    CHECK(rebooted.product.settings().relay_mode == uplink::RelayMode::Wide);
    CHECK(rebooted.product.settings().feed_source == skypost::FeedSource::Both);
}

TEST_CASE("skypost link: Bluetooth set requires a button press and expires if ignored") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);

    const skypost::pages::Page page_before = rig.product.screen().page();
    send_config(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"BLE-UNIT\"}");
    CHECK(last_reply(rig, kBleSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"pending\":true,"
          "\"reason\":\"confirm\"}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Settings);
    CHECK(rig.snapshot().prompt == skypost::PromptKind::Settings);
    CHECK(std::string(rig.product.settings().station_name).empty());

    send_config(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"SECOND\"}");
    CHECK(last_reply(rig, kBleSession).find("\"reason\":\"prompt_pending\"") != std::string::npos);

    rig.press();
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Settings);
    CHECK(std::string(rig.product.settings().station_name).empty());

    settle_prompt(rig);
    rig.press();
    CHECK(last_reply(rig, kBleSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(rig.product.screen().page() == page_before);
    CHECK(std::string(rig.product.settings().station_name) == "BLE-UNIT");

    send_config(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"CANCELLED\"}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Settings);
    settle_prompt(rig);
    hold_cancel(rig);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(last_reply(rig, kBleSession).find("\"reason\":\"cancelled\"") != std::string::npos);
    CHECK(std::string(rig.product.settings().station_name) == "BLE-UNIT");

    reconnect(rig, kBleSession);
    send_config(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"NEVER\"}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Settings);
    rig.rest(skypost::LinkService::kPromptCeilingMs + 100);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(last_reply(rig, kBleSession).find("\"reason\":\"expired\"") != std::string::npos);
    CHECK(std::string(rig.product.settings().station_name) == "BLE-UNIT");
}

TEST_CASE(
    "skypost link: set refuses invalid wifi, foreign keys, critical battery and flash failure") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kUsbSession, "{\"command\":\"set\",\"wifi_passphrase\":\"short\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"invalid\"") != std::string::npos);

    send_config(rig, kUsbSession, "{\"command\":\"set\",\"callsign\":\"D-KXYZ\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"invalid\"") != std::string::npos);

    send_config(rig, kUsbSession, "{\"command\":\"set\",\"wifi_ssid\":\"\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"invalid\"") != std::string::npos);
    CHECK(std::string(rig.product.settings().wifi_ssid) == kStationSsid);

    rig.wifi.accepted_passphrase = "";
    send_config(rig, kUsbSession,
                "{\"command\":\"set\",\"wifi_ssid\":\"OpenClub\",\"wifi_passphrase\":\"\"}");
    CHECK(last_reply(rig, kUsbSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(std::string(rig.product.settings().wifi_ssid) == "OpenClub");
    CHECK(std::string(rig.product.settings().wifi_passphrase).empty());

    rig.key_value.refuse_writes = true;
    send_config(rig, kUsbSession, "{\"command\":\"set\",\"station_name\":\"NO-FLASH\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"flash\"") != std::string::npos);
    CHECK(std::string(rig.product.settings().station_name).empty());
    rig.key_value.refuse_writes = false;

    rig.power.external_power = false;
    rig.power.battery_mv = 3440;
    rig.rest(power::kBatteryPeriodMs * 4);
    REQUIRE(rig.snapshot().power.level == power::PowerLevel::Critical);
    send_config(rig, kUsbSession, "{\"command\":\"set\",\"station_name\":\"LOW-BAT\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"low_power\"") != std::string::npos);
}

TEST_CASE("skypost link: USB activates without a button press and updates BLE name") {
    TBeamRig rig(std::nullopt);
    rig.bring_up();
    REQUIRE_FALSE(rig.product.link().activated());
    CHECK(rig.link.advertised == "activate 3F2A skyPost");

    rig.link.raise_usb_link();
    rig.run_ms(50);
    rig.random.queue(kUnitNonce);

    send_config(rig, kUsbSession, "{\"command\":\"challenge\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"command\":\"challenge\"") != std::string::npos);

    send_config(rig, kUsbSession, signed_register_json());
    const std::string registration = last_reply(rig, kUsbSession);
    CHECK(registration.find("\"command\":\"registration\"") != std::string::npos);
    CHECK(registration.find("\"product\":\"skypost\"") != std::string::npos);
    CHECK(registration.find("\"variant\":\"deck\"") != std::string::npos);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);

    send_config(rig, kUsbSession, signed_unlock_json(kStationSerial));
    CHECK(last_reply(rig, kUsbSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"unlock\"}");
    CHECK(rig.product.link().activated());
    CHECK(rig.product.link().serial() == kStationSerial);
    CHECK(rig.link.advertised == "skyPost Deck 000012");

    send_config(rig, kUsbSession,
                "{\"command\":\"attest\",\"server_nonce\":\"" +
                    hex_of(ConstByteSpan(kServerNonce.data(), kServerNonce.size())) + "\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"command\":\"attestation\"") != std::string::npos);
}

TEST_CASE("skypost link: Bluetooth activation requires a button press and isolates peers") {
    TBeamRig rig(std::nullopt);
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    rig.random.queue(kUnitNonce);

    send_config(rig, kBleSession, "{\"command\":\"challenge\"}");
    CHECK(last_reply(rig, kBleSession).find("\"command\":\"challenge\"") != std::string::npos);

    send_config(rig, kBleSession, signed_register_json());
    CHECK(last_reply(rig, kBleSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"pending\":true,"
          "\"reason\":\"confirm_register\"}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Register);

    settle_prompt(rig);
    rig.press();
    CHECK(last_reply(rig, kBleSession).find("\"command\":\"registration\"") != std::string::npos);

    rig.link.drop_link(kBleSession);
    rig.link.raise_link(kBlePeerTwo);
    rig.run_ms(50);
    send_config(rig, kBlePeerTwo, signed_unlock_json(kStationSerial));
    CHECK(last_reply(rig, kBlePeerTwo).find("\"reason\":\"no_session\"") != std::string::npos);
    CHECK_FALSE(rig.product.link().activated());
}

TEST_CASE("skypost link: USB DFU opens upload window immediately and installs staged image") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kUsbSession, "{\"command\":\"update\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"command\":\"update\"") != std::string::npos);
    CHECK(last_reply(rig, kUsbSession).find("\"image\":\"confirmed\"") != std::string::npos);

    rig.dfu.release = true;
    send_config(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.4.0+1\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"reason\":\"older\"") != std::string::npos);

    send_config(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.5.0+200\"}");
    CHECK(last_reply(rig, kUsbSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"dfu\"}");
    CHECK(rig.product.link().upload_allowed());
    CHECK(rig.dfu.upload_allowed_published);
    CHECK(rig.dfu.approved_version_published == ports::ImageVersion{0, 5, 0, 200});

    rig.dfu.staged_version_valid = true;
    rig.dfu.staged_image_version = {0, 5, 0, 200};
    rig.dfu.finished_upload = true;
    rig.run_ms(50);

    CHECK(last_reply(rig, kUsbSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"install\"}");
    CHECK(rig.dfu.swap_requests == 1);
    CHECK(rig.dfu.triggered == 0);
    CHECK(rig.key_value.writes_of("update") == 1);
    CHECK(rig.key_value.writes_of("install.report") == 1);
    uint8_t marker = 0;
    size_t marker_bytes = 0;
    CHECK(rig.key_value.read(skypost::UpdateService::kOtaTrialKey, &marker, sizeof(marker),
                             marker_bytes) == Status::NotFound);

    rig.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(rig.dfu.triggered == 1);
}

TEST_CASE("skypost link: Bluetooth DFU requires a button press and refuses wrong version") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);

    send_config(rig, kBleSession, "{\"command\":\"dfu\",\"version\":\"0.5.0+200\"}");
    CHECK(last_reply(rig, kBleSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"pending\":true,"
          "\"reason\":\"confirm_dfu\"}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Update);
    CHECK_FALSE(rig.dfu.upload_allowed_published);

    settle_prompt(rig);
    rig.press();
    CHECK(last_reply(rig, kBleSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"dfu\"}");
    CHECK(rig.dfu.upload_allowed_published);

    rig.dfu.staged_version_valid = true;
    rig.dfu.staged_image_version = {0, 5, 1, 201};
    rig.dfu.finished_upload = true;
    rig.run_ms(50);

    CHECK(last_reply(rig, kBleSession).find("\"reason\":\"not_approved\"") != std::string::npos);
    CHECK_FALSE(rig.dfu.upload_allowed_published);
    CHECK(rig.dfu.triggered == 0);

    send_config(rig, kBleSession, "{\"command\":\"install_report\"}");
    CHECK(last_reply(rig, kBleSession).find("\"landed_check\":\"matched\"") != std::string::npos);
}

TEST_CASE("skypost link: held install ack waits to reboot without dividing by zero") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.5.0+200\"}");
    rig.link.hold_session(kUsbSession, true);
    rig.dfu.staged_version_valid = true;
    rig.dfu.staged_image_version = {0, 5, 0, 200};
    rig.dfu.finished_upload = true;
    rig.rest(skypost::Station::kRebootSettleMs + 200);
    CHECK(rig.dfu.triggered == 0);
    CHECK(rig.snapshot().update.progress_percent == 0);

    rig.link.hold_session(kUsbSession, false);
    rig.rest(200);
    CHECK(last_reply(rig, kUsbSession) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"install\"}");
    CHECK(rig.dfu.triggered == 1);
}

TEST_CASE("skypost link: saved dev settings never clear a production build's production_key") {
    TBeamRig dev;
    dev.bring_up();
    dev.link.raise_usb_link();
    dev.run_ms(50);
    send_config(dev, kUsbSession, "{\"command\":\"set\",\"station_name\":\"PROD-UPGRADE\"}");
    REQUIRE(last_reply(dev, kUsbSession) ==
            "{\"command\":\"acknowledgement\",\"acknowledge\":true}");

    TBeamRig prod;
    prod.dfu.release = true;
    uint8_t blob[skypost::kSettingsBlobBytes];
    size_t blob_bytes = 0;
    REQUIRE(is_ok(
        dev.key_value.read(skypost::LinkService::kSettingsKey, blob, sizeof(blob), blob_bytes)));
    REQUIRE(is_ok(prod.key_value.write(skypost::LinkService::kSettingsKey, blob, blob_bytes)));
    prod.boot();
    prod.second();
    CHECK(prod.snapshot().station.production_key);
    CHECK(std::string(prod.product.settings().station_name) == "PROD-UPGRADE");
}

TEST_CASE("skypost link: a local DFU answers busy while Wi-Fi downloads, verifies or reboots" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.offer(kOffered, kLongImageBytes);
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    const auto check_busy = [&rig] {
        send_config(rig, kBleSession, kDfuRequest);
        CHECK(last_reply(rig, kBleSession) == config_refusal("busy"));
        CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
        CHECK_FALSE(rig.dfu.upload_allowed_published);
    };

    rest_until(rig, skypost::UpdateStage::Downloading);
    rig.server.polls_to_block = kStalled;
    check_busy();
    CHECK(rig.snapshot().update.stage == skypost::UpdateStage::Downloading);
    rig.server.polls_to_block = 0;

    rest_until(rig, skypost::UpdateStage::Verifying);
    check_busy();
    CHECK(rig.snapshot().update.stage == skypost::UpdateStage::Verifying);

    rest_until(rig, skypost::UpdateStage::Rebooting);
    check_busy();

    rig.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(rig.dfu.triggered == 1);
    CHECK(
        std::equal(rig.server.image.begin(), rig.server.image.end(), rig.staging.bytes().begin()));
}

TEST_CASE("skypost link: the cable gets busy too, and an image on trial keeps its fallback") {
    TBeamRig rig;
    rig.offer(kOffered);
    rig.bring_up();
    rig.link.raise_usb_link();
    rest_until(rig, skypost::UpdateStage::Downloading);
    rig.server.polls_to_block = kStalled;
    send_config(rig, kUsbSession, kDfuRequest);
    CHECK(last_reply(rig, kUsbSession) == config_refusal("busy"));
    CHECK_FALSE(rig.dfu.upload_allowed_published);

    TBeamRig trial;
    trial.mark_ota_trial();
    trial.pps = false;
    trial.bring_up();
    trial.link.raise_usb_link();
    send_config(trial, kUsbSession, kDfuRequest);
    CHECK(last_reply(trial, kUsbSession) == config_refusal("busy"));
    CHECK_FALSE(trial.dfu.upload_allowed_published);
}

TEST_CASE("skypost link: a DFU prompt keeps Wi-Fi out of staging until it expires" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    bring_up_with_wifi_about_to_start(rig);
    ask_for_dfu(rig);

    rig.rest(skypost::LinkService::kPromptCeilingMs - 1000);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Update);
    CHECK(rig.snapshot().relay.idle_ms > skypost::UpdateService::kIdleBeforeInstallMs);
    CHECK(rig.snapshot().update.stage == skypost::UpdateStage::Waiting);
    CHECK(rig.staging.erases == 0);

    rig.rest(1100);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(last_reply(rig, kBleSession) == config_refusal("expired"));
    rig.rest(10000);
    CHECK(rig.dfu.triggered == 1);
}

TEST_CASE("skypost link: every way a DFU ends without a swap gives staging back to Wi-Fi") {
    const struct {
        const char* ending;
        const char* reason;
        void (*end)(TBeamRig&);
    } rows[] = {
        {"cancelled", "cancelled",
         [](TBeamRig& rig) {
             settle_prompt(rig);
             hold_cancel(rig);
         }},
        {"disconnected at the prompt", nullptr,
         [](TBeamRig& rig) { rig.link.drop_link(kBleSession); }},
        {"under half a charge at approval", "low_power",
         [](TBeamRig& rig) {
             rig.power.external_power = false;
             rig.power.soc_percent = 49;
             rig.rest(power::kBatteryPeriodMs * 2);
             rig.press();
         }},
        {"disconnected during the upload", nullptr,
         [](TBeamRig& rig) {
             approve(rig);
             REQUIRE(rig.dfu.upload_allowed_published);
             rig.link.drop_link(kBleSession);
         }},
        {"another image uploaded", "not_approved",
         [](TBeamRig& rig) {
             approve(rig);
             finish_upload(rig, {0, 5, 1, 201});
         }},
        {"swap refused", "flash",
         [](TBeamRig& rig) {
             approve(rig);
             rig.dfu.swap_request.error = -1;
             finish_upload(rig, kRequested);
         }},
        {"window expired", "window_closed",
         [](TBeamRig& rig) {
             approve(rig);
             rig.rest(skypost::LinkService::kUploadWindowMs - 1000);
             CHECK(rig.staging.erases == 0);
             rig.rest(1000);
         }},
    };
    for (const auto& row : rows) {
        const std::string ending = row.ending;
        CAPTURE(ending);
        TBeamRig rig;
        bring_up_with_wifi_about_to_start(rig);
        ask_for_dfu(rig);
        rig.rest(6000);
        CHECK(rig.staging.erases == 0);
        row.end(rig);
        rig.run_ms(50);
        CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
        CHECK_FALSE(rig.dfu.upload_allowed_published);
        if (row.reason != nullptr)
            CHECK(last_reply(rig, kBleSession) == config_refusal(row.reason));

        rig.power.external_power = true;
        rig.dfu.swap_request.error = 0;
        rig.rest(20000);
        CHECK(rig.dfu.triggered == 1);
        CHECK(rig.staging.erases > 0);
    }
}

TEST_CASE("skypost link: a finished upload keeps staging until its verdict, its peer gone or not") {
    TBeamRig rig;
    bring_up_with_wifi_about_to_start(rig);
    ask_for_dfu(rig);
    approve(rig);
    rig.rest(10000);
    finish_upload(rig, kRequested);
    rig.link.drop_link(kBleSession);
    rig.link.raise_link(kBlePeerTwo);
    send_config(rig, kBlePeerTwo, kDfuRequest);
    CHECK(last_reply(rig, kBlePeerTwo) == config_refusal("busy"));
    CHECK(rig.dfu.swap_requests == 1);
    CHECK(rig.link.count_to(kBlePeerTwo, events::Endpoint::Config) == 1);
    rig.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(rig.dfu.triggered == 1);
    CHECK(rig.staging.erases == 0);
}

TEST_CASE(
    "skypost link: a DFU request during the post-install reboot settle answers busy and keeps the "
    "upload gate closed" *
    doctest::test_suite("main")) {
    TBeamRig usb;
    usb.bring_up();
    usb.link.raise_usb_link();
    usb.run_ms(50);

    send_config(usb, kUsbSession, kDfuRequest);
    REQUIRE(usb.dfu.upload_allowed_published);
    finish_upload(usb, kRequested);
    usb.run_ms(50);
    REQUIRE(last_reply(usb, kUsbSession) ==
            "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"install\"}");
    REQUIRE(usb.snapshot().update.stage == skypost::UpdateStage::Rebooting);
    REQUIRE(usb.dfu.triggered == 0);
    REQUIRE_FALSE(usb.dfu.upload_allowed_published);

    send_config(usb, kUsbSession, kDfuRequest);
    CHECK(last_reply(usb, kUsbSession) == config_refusal("busy"));
    CHECK_FALSE(usb.product.link().upload_allowed());
    CHECK_FALSE(usb.dfu.upload_allowed_published);
    CHECK(usb.product.link().prompt() == skypost::PromptKind::None);

    usb.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(usb.dfu.triggered == 1);

    TBeamRig ble;
    ble.bring_up();
    ble.link.raise_link(kBleSession);
    ble.run_ms(50);

    ask_for_dfu(ble);
    approve(ble);
    finish_upload(ble, kRequested);
    ble.run_ms(50);
    REQUIRE(ble.snapshot().update.stage == skypost::UpdateStage::Rebooting);
    REQUIRE(ble.dfu.triggered == 0);

    send_config(ble, kBleSession, kDfuRequest);
    CHECK(last_reply(ble, kBleSession) == config_refusal("busy"));
    CHECK_FALSE(ble.product.link().upload_allowed());
    CHECK_FALSE(ble.dfu.upload_allowed_published);
    CHECK(ble.product.link().prompt() == skypost::PromptKind::None);

    ble.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(ble.dfu.triggered == 1);
}

TEST_CASE("skypost link: an upload that finished earlier never holds staging for a later prompt") {
    TBeamRig rig;
    bring_up_with_wifi_about_to_start(rig);
    ask_for_dfu(rig);
    approve(rig);
    finish_upload(rig, {0, 5, 1, 201});
    rig.run_ms(50);
    REQUIRE(last_reply(rig, kBleSession) == config_refusal("not_approved"));

    ask_for_dfu(rig);
    REQUIRE(rig.dfu.finished_upload);
    rig.link.drop_link(kBleSession);
    rig.rest(20000);
    CHECK(rig.dfu.triggered == 1);
    CHECK(rig.staging.erases > 0);
}

TEST_CASE("skypost link: a phone may ask again while its upload window is open") {
    TBeamRig rig;
    rig.dfu.release = true;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    ask_for_dfu(rig);
    approve(rig);
    REQUIRE(rig.product.link().upload_allowed());

    send_config(rig, kBleSession, "{\"command\":\"dfu\",\"version\":\"0.4.0+1\"}");
    CHECK(last_reply(rig, kBleSession) == config_refusal("older"));
    CHECK(rig.product.link().upload_allowed());

    ask_for_dfu(rig);
    CHECK_FALSE(rig.dfu.upload_allowed_published);
    approve(rig);
    CHECK(rig.dfu.upload_allowed_published);
}

TEST_CASE("skypost link: a local swap needs the mains or half a charge, as Wi-Fi does" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.power.external_power = false;
    rig.power.soc_percent = 49;
    rig.bring_up();
    rig.link.raise_usb_link();
    send_config(rig, kUsbSession, kDfuRequest);
    CHECK(last_reply(rig, kUsbSession) == config_refusal("low_power"));
    send_config(rig, kUsbSession, "{\"command\":\"update\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"swap_powered\":false") != std::string::npos);

    rig.power.soc_percent = 50;
    rig.rest(power::kBatteryPeriodMs * 2);
    send_config(rig, kUsbSession, kDfuRequest);
    CHECK(rig.dfu.upload_allowed_published);

    rig.power.soc_percent = 49;
    rig.rest(power::kBatteryPeriodMs * 2);
    finish_upload(rig, kRequested);
    rig.run_ms(50);
    CHECK(last_reply(rig, kUsbSession) == config_refusal("low_power"));
    CHECK(rig.dfu.swap_requests == 0);
    CHECK_FALSE(rig.dfu.upload_allowed_published);
}

TEST_CASE("skypost link: a peer refused on the device cannot prompt again until it reconnects" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    ask_for_dfu(rig);
    settle_prompt(rig);
    hold_cancel(rig);
    CHECK(last_reply(rig, kBleSession) == config_refusal("cancelled"));

    const uint32_t staged = rig.product.link().prompts_staged();
    for (const char* request : {kDfuRequest, "{\"command\":\"set\",\"station_name\":\"AGAIN\"}"}) {
        send_config(rig, kBleSession, request);
        CHECK(last_reply(rig, kBleSession) == config_refusal("refused_on_device"));
    }
    rig.rest(skypost::LinkService::kPromptCeilingMs * 2);
    send_config(rig, kBleSession, kDfuRequest);
    CHECK(last_reply(rig, kBleSession) == config_refusal("refused_on_device"));
    CHECK(rig.product.link().prompts_staged() == staged);

    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    CHECK(last_reply(rig, kBleSession).find("\"command\":\"config\"") != std::string::npos);

    reconnect(rig, kBleSession);
    ask_for_dfu(rig);
}

TEST_CASE("skypost link: a cancelled prompt closes the upload window opened before it") {
    TBeamRig rig;
    bring_up_with_wifi_about_to_start(rig);
    ask_for_dfu(rig);
    approve(rig);
    REQUIRE(rig.dfu.upload_allowed_published);

    send_config(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"LATER\"}");
    REQUIRE(rig.product.link().prompt() == skypost::PromptKind::Settings);
    CHECK(rig.dfu.upload_allowed_published);
    settle_prompt(rig);
    hold_cancel(rig);
    CHECK(last_reply(rig, kBleSession) == config_refusal("cancelled"));
    CHECK_FALSE(rig.product.link().upload_allowed());
    CHECK_FALSE(rig.dfu.upload_allowed_published);
    rig.rest(20000);
    CHECK(rig.dfu.triggered == 1);
}

TEST_CASE("skypost link: a held reply leaves before the requests behind it are read" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    rig.link.clear();
    rig.link.hold_session(kBleSession, true);
    for (const char* request :
         {"{\"command\":\"get\"}", "{\"command\":\"status\"}", "{\"command\":\"update\"}"})
        REQUIRE(rig.link.push_rx(link_frame(events::Endpoint::Config, kBleSession, request)));
    rig.run_ms(500);
    CHECK(rig.product.link().replying());
    CHECK(rig.link.sent.empty());

    rig.link.hold_session(kBleSession, false);
    rig.run_ms(50);
    REQUIRE(rig.link.sent.size() == 3);
    CHECK(link_text(rig.link.sent[0].bytes).find("\"command\":\"config\"") != std::string::npos);
    CHECK(link_text(rig.link.sent[1].bytes).find("\"command\":\"status\"") != std::string::npos);
    CHECK(link_text(rig.link.sent[2].bytes).find("\"command\":\"update\"") != std::string::npos);
    CHECK(rig.product.link().link_drops() == 0);
}

TEST_CASE("skypost link: a verdict reached behind a held reply is sent after it") {
    const struct {
        const char* verdict;
        void (*approach)(TBeamRig&);
        void (*reach)(TBeamRig&);
    } rows[] = {
        {"cancelled",
         [](TBeamRig& rig) {
             settle_prompt(rig);
             rig.contact(true);
             rig.rest(power::kLongPressHoldMs + 100);
         },
         [](TBeamRig& rig) { rig.contact(false); }},
        {"expired", [](TBeamRig& rig) { rig.rest(skypost::LinkService::kPromptCeilingMs - 1000); },
         [](TBeamRig& rig) { rig.rest(1500); }}};
    for (const auto& row : rows) {
        const std::string verdict = row.verdict;
        CAPTURE(verdict);
        TBeamRig rig;
        rig.bring_up();
        rig.link.raise_link(kBleSession);
        ask_for_dfu(rig);
        row.approach(rig);
        rig.link.clear();
        rig.link.hold_session(kBleSession, true);
        send_config(rig, kBleSession, "{\"command\":\"status\"}");
        row.reach(rig);
        CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
        CHECK(rig.link.sent.empty());

        rig.link.hold_session(kBleSession, false);
        rig.run_ms(50);
        REQUIRE(rig.link.sent.size() == 2);
        CHECK(link_text(rig.link.sent[0].bytes).find("\"command\":\"status\"") !=
              std::string::npos);
        CHECK(link_text(rig.link.sent[1].bytes) == config_refusal(row.verdict));
        CHECK(rig.product.link().link_drops() == 0);
    }
}

TEST_CASE("skypost link: a request from a connection that is gone is never answered or claimed" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    rig.link.clear();
    REQUIRE(rig.link.push_rx(link_frame(events::Endpoint::Config, kBleSession, kDfuRequest)));
    reconnect(rig, kBleSession);
    CHECK(rig.link.sent.empty());
    CHECK(rig.product.link().prompts_staged() == 0);
    CHECK(rig.product.link().link_drops() == 0);

    rig.link.raise_link(kBlePeerTwo);
    send_config(rig, kBlePeerTwo, "{\"command\":\"get\"}");
    CHECK(last_reply(rig, kBlePeerTwo).find("\"command\":\"config\"") != std::string::npos);
}

TEST_CASE("skypost link: a holder whose disconnect event was lost gives up its claim and prompt") {
    TBeamRig rig;
    bring_up_with_wifi_about_to_start(rig);
    ask_for_dfu(rig);
    rig.link.drop_link(kBleSession);
    events::LinkEvent lost{};
    while (rig.bus.link_events.pop(lost)) continue;

    rig.link.raise_link(kBlePeerTwo);
    send_config(rig, kBlePeerTwo, "{\"command\":\"get\"}");
    CHECK(last_reply(rig, kBlePeerTwo).find("\"command\":\"config\"") != std::string::npos);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    rig.rest(20000);
    CHECK(rig.dfu.triggered == 1);
}

TEST_CASE("skypost link: Go refuses skyPost-only set keys as invalid without prompting") {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    const identity::Activation activation{0x0012, 0x3F2A};
    const std::optional<comms::OwnTransponderHeard> no_transponder{};
    const std::optional<traffic::AboardHeard> no_aboard{};
    go::SettingsStore store(settings, activation, no_transponder, no_aboard);
    common::ConfigService config(link, store);
    link.raise_link(1);
    config.on_rx(config_frame("{\"command\":\"set\",\"wifi_ssid\":\"Club\"}"));
    CHECK(link_text(link.last().bytes) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"invalid\"}");
    CHECK(config.pending() == common::Pending::None);
}

TEST_CASE(
    "skypost link: identity advertises station_status and wifi_update capabilities within its MTU "
    "bound" *
    doctest::test_suite("main")) {
    TBeamRig rig;
    rig.dfu.running_image_version = dfu::kWidestVersion;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);

    send_config(rig, kBleSession, "{\"command\":\"identity\"}");
    const std::string raw = rig.link.last_to(kBleSession);
    const std::string text = link_text(raw);
    const uint32_t expected_caps =
        (uint32_t{1} << static_cast<uint8_t>(link::Capability::StationStatus)) |
        (uint32_t{1} << static_cast<uint8_t>(link::Capability::Browsers)) |
        (uint32_t{1} << static_cast<uint8_t>(link::Capability::WifiUpdate));
    CHECK(text.find("\"capabilities\":" + std::to_string(expected_caps)) != std::string::npos);
    CHECK(raw.size() <= size_t(skypost::LinkService::kIdentityFrameBytes));
    CHECK(raw.size() <= size_t(comms::kSmallestSupportedPayloadBytes));

    rig.link.declare_payload_bytes(kBleSession, static_cast<uint16_t>(raw.size() - 1));
    send_config(rig, kBleSession, "{\"command\":\"identity\"}");
    CHECK(last_reply(rig, kBleSession) == kSmallMtuRefusal);
    CHECK(rig.product.link().link_drops() == 0);
}

TEST_CASE(
    "skypost link: station_status matches the OLED snapshot and exposes Wi-Fi join error without "
    "PPS" *
    doctest::test_suite("main")) {
    TBeamRig rig;
    rig.pps = false;
    rig.wifi.accepted_passphrase = "different-secret";
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    REQUIRE(skypost::relay_status(rig.snapshot()) == skypost::RelayStatusReason::TxOffNoPps);
    send_config(rig, kUsbSession, "{\"command\":\"station_status\"}");
    const std::string indoor = last_reply(rig, kUsbSession);
    CHECK(indoor.find("\"command\":\"station_status\"") != std::string::npos);
    CHECK(indoor.find("\"relay\":\"no_pps\"") != std::string::npos);
    CHECK(indoor.find("\"pps_locked\":false") != std::string::npos);
    CHECK(indoor.find("\"wifi\":\"connecting\"") != std::string::npos);
    CHECK(indoor.find("\"wifi_join_error\":\"wrong_password\"") != std::string::npos);
    CHECK(indoor.find("\"wifi_rssi_dbm\"") == std::string::npos);

    send_config(rig, kUsbSession,
                "{\"command\":\"set\",\"wifi_ssid\":\"Clubhouse\","
                "\"wifi_passphrase\":\"different-secret\"}");
    REQUIRE(last_reply(rig, kUsbSession) ==
            "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    rig.second();
    send_config(rig, kUsbSession, "{\"command\":\"station_status\"}");
    const std::string joined = last_reply(rig, kUsbSession);
    CHECK(joined.find("\"relay\":\"no_pps\"") != std::string::npos);
    CHECK(joined.find("\"wifi\":\"connected\"") != std::string::npos);
    CHECK(joined.find("\"wifi_join_error\"") == std::string::npos);
    CHECK(joined.find("\"wifi_rssi_dbm\":-60") != std::string::npos);

    rig.pps = true;
    rig.seconds(3);
    rig.glider_second();
    REQUIRE(skypost::relay_status(rig.snapshot()) == skypost::RelayStatusReason::Relaying);
    send_config(rig, kUsbSession, "{\"command\":\"station_status\"}");
    const std::string relaying = last_reply(rig, kUsbSession);
    CHECK(relaying.find("\"relay\":\"relaying\"") != std::string::npos);
    CHECK(relaying.find("\"pps_locked\":true") != std::string::npos);
    CHECK(relaying.find("\"ogn_connected\":true") != std::string::npos);
    CHECK(relaying.find("\"radio_healthy\":true") != std::string::npos);
    CHECK(relaying.find("\"list_fresh\":true") != std::string::npos);
    CHECK(relaying.find("\"aircraft_count\":1") != std::string::npos);
}

TEST_CASE(
    "skypost link: station_status at its worst case fits the 182-byte BLE MTU and refuses smaller "
    "links" *
    doctest::test_suite("main")) {
    skypost::StationSnapshot worst{};
    worst.power.read = true;
    worst.power.external_power = true;
    worst.power.charging = true;
    worst.power.percent_valid = true;
    worst.power.percent = 100;
    worst.power.level = power::PowerLevel::Normal;
    worst.feed.wifi.status = ports::WifiStatus::Connected;
    worst.feed.wifi.join_error = ports::WifiJoinError::NoAddress;
    worst.feed.wifi.rssi_dbm = -127;
    worst.feed.source = skypost::FeedSource::Both;
    worst.feed.ogn_connected = true;
    worst.feed.adsbfi_connected = true;
    worst.feed.last_error = ports::FeedError::LineTooLong;
    worst.gnss.fix_valid = true;
    worst.gnss.satellites = 99;
    worst.gnss.pps_locked = true;
    worst.relay.radio_healthy = true;
    worst.relay.airtime_left = true;
    worst.relay.airtime_permille = 1000;
    worst.relay.aircraft = 40;
    worst.list.loaded = true;
    worst.list.fresh = true;
    worst.list.age_s = UINT32_MAX;
    worst.station.activated = true;
    worst.update.stage = skypost::UpdateStage::Downloading;
    worst.update.progress_percent = 100;
    worst.update.checked_s_ago = UINT32_MAX;

    uint8_t frame[comms::kSmallestSupportedPayloadBytes];
    const int bytes = skypost::format_station_status(worst, frame, static_cast<int>(sizeof(frame)));
    REQUIRE(bytes > 0);
    CHECK(bytes <= comms::kSmallestSupportedPayloadBytes);
    const cbor::Reader reader(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    CHECK(reader.valid());
    CHECK(reader.count() == 25);

    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    send_config(rig, kBleSession, "{\"command\":\"station_status\"}");
    const size_t exact = rig.link.last_to(kBleSession).size();
    REQUIRE(exact > 0);
    REQUIRE(exact <= size_t(comms::kSmallestSupportedPayloadBytes));

    rig.link.declare_payload_bytes(kBleSession, static_cast<uint16_t>(exact - 1));
    send_config(rig, kBleSession, "{\"command\":\"station_status\"}");
    CHECK(last_reply(rig, kBleSession) == kSmallMtuRefusal);
    CHECK(rig.product.link().link_drops() == 0);
}

TEST_CASE(
    "skypost link: station_status notifications coalesce changes and wait behind held replies and "
    "verdicts" *
    doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    ask_for_dfu(rig);
    rig.rest(skypost::LinkService::kPromptCeilingMs - 1000);
    rig.link.clear();

    rig.link.hold_session(kBleSession, true);
    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    rig.wifi.in_range = false;
    rig.pps = false;
    rig.chip.busy_stuck = true;
    rig.rest(1500);
    CHECK(rig.link.sent.empty());
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(rig.product.link().link_drops() == 0);

    rig.link.hold_session(kBleSession, false);
    rig.run_ms(50);
    REQUIRE(rig.link.sent.size() == 3);
    CHECK(link_text(rig.link.sent[0].bytes).find("\"command\":\"config\"") != std::string::npos);
    CHECK(link_text(rig.link.sent[1].bytes) == config_refusal("expired"));
    const std::string pushed = link_text(rig.link.sent[2].bytes);
    CHECK(pushed.find("\"command\":\"station_status\"") != std::string::npos);
    CHECK(pushed.find("\"relay\":\"no_pps\"") != std::string::npos);
    CHECK(pushed.find("\"wifi\":\"disconnected\"") != std::string::npos);
    CHECK(pushed.find("\"wifi_join_error\":\"not_found\"") != std::string::npos);
    CHECK(pushed.find("\"pps_locked\":false") != std::string::npos);
    CHECK(rig.product.link().link_drops() == 0);

    rig.link.clear();
    rig.link.force_status(Status::WouldBlock, false);
    rig.wifi.in_range = true;
    rig.pps = true;
    rig.chip.busy_stuck = false;
    rig.seconds(3);
    CHECK(rig.link.sent.empty());
    CHECK_FALSE(rig.product.link().replying());
    CHECK(rig.product.link().link_drops() == 0);

    rig.link.force_status(Status::Ok);
    rig.run_ms(50);
    REQUIRE(rig.link.sent.size() == 1);
    const std::string recovered = link_text(rig.link.sent[0].bytes);
    CHECK(recovered.find("\"command\":\"station_status\"") != std::string::npos);
    CHECK(recovered.find("\"relay\":\"no_aircraft\"") != std::string::npos);
    CHECK(recovered.find("\"wifi\":\"connected\"") != std::string::npos);
    CHECK(recovered.find("\"pps_locked\":true") != std::string::npos);
    CHECK(rig.product.link().link_drops() == 0);
}

TEST_CASE(
    "skypost link: config omits default feed endpoints and fits 182-byte BLE links at worst-case "
    "UTF-8 lengths" *
    doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.link.declare_payload_bytes(comms::kSmallestSupportedPayloadBytes);
    rig.link.raise_link(kBleSession);
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kBleSession, "{\"command\":\"defaults\"}");
    const std::string defaults_raw = rig.link.last_to(kBleSession);
    const std::string defaults_text = link_text(defaults_raw);
    CHECK(defaults_raw.size() <= size_t(comms::kSmallestSupportedPayloadBytes));
    CHECK(defaults_text.find("\"ogn_host\":\"aprs.glidernet.org\"") != std::string::npos);
    CHECK(defaults_text.find("\"ogn_port\":14580") != std::string::npos);
    CHECK(defaults_text.find("\"adsbfi_host\":\"opendata.adsb.fi\"") != std::string::npos);
    CHECK(defaults_text.find("\"adsbfi_port\":443") != std::string::npos);

    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    const std::string initial_text = last_reply(rig, kBleSession);
    CHECK(initial_text.find("\"ogn_host\"") == std::string::npos);
    CHECK(initial_text.find("\"ogn_port\"") == std::string::npos);
    CHECK(initial_text.find("\"adsbfi_host\"") == std::string::npos);
    CHECK(initial_text.find("\"adsbfi_port\"") == std::string::npos);

    std::string max_utf8_ssid;
    for (int i = 0; i < 16; i++) max_utf8_ssid += "\xC3\xA9";
    REQUIRE(max_utf8_ssid.size() == 32);
    std::string max_utf8_pass;
    for (int i = 0; i < 32; i++) max_utf8_pass += "\xC3\xA9";
    REQUIRE(max_utf8_pass.size() == 64);
    std::string max_utf8_name;
    for (int i = 0; i < 11; i++) max_utf8_name += "\xC3\xA9";
    max_utf8_name += "A";
    REQUIRE(max_utf8_name.size() == 23);

    rig.wifi.accepted_passphrase = max_utf8_pass;
    const std::string core_set = "{\"command\":\"set\",\"station_name\":\"" + max_utf8_name +
                                 "\",\"wifi_ssid\":\"" + max_utf8_ssid +
                                 "\",\"wifi_passphrase\":\"" + max_utf8_pass +
                                 "\",\"relay_mode\":\"wide\",\"feed_source\":\"both\","
                                 "\"antenna_gain_centi_dbd\":-1000,\"cable_loss_centi_db\":1000}";
    const events::RxFrame core_frame =
        link_frame(events::Endpoint::Config, kBleSession, core_set.c_str());
    CHECK(core_frame.bytes <= comms::kSmallestSupportedPayloadBytes);
    send_config(rig, kBleSession, core_set);
    REQUIRE(last_reply(rig, kBleSession).find("\"reason\":\"confirm\"") != std::string::npos);
    approve(rig);
    CHECK(last_reply(rig, kBleSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");

    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    const std::string core_get_raw = rig.link.last_to(kBleSession);
    CHECK(core_get_raw.size() <= size_t(comms::kSmallestSupportedPayloadBytes));
    CHECK(std::string(rig.product.settings().wifi_ssid) == max_utf8_ssid);
    CHECK(std::string(rig.product.settings().station_name) == max_utf8_name);

    const std::string long_ogn(63, 'o');
    const std::string long_adsb(63, 'a');
    send_config(rig, kBleSession,
                "{\"command\":\"set\",\"ogn_host\":\"" + long_ogn + "\",\"ogn_port\":15580}");
    REQUIRE(last_reply(rig, kBleSession).find("\"reason\":\"confirm\"") != std::string::npos);
    approve(rig);
    CHECK(last_reply(rig, kBleSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    CHECK(rig.link.last_to(kBleSession).size() <= size_t(comms::kSmallestSupportedPayloadBytes));
    CHECK(last_reply(rig, kBleSession).find("\"ogn_host\":\"" + long_ogn + "\"") !=
          std::string::npos);
    CHECK(last_reply(rig, kBleSession).find("\"ogn_port\":15580") != std::string::npos);
    CHECK(last_reply(rig, kBleSession).find("\"adsbfi_host\"") == std::string::npos);

    send_config(rig, kBleSession,
                "{\"command\":\"set\",\"adsbfi_host\":\"" + long_adsb + "\",\"adsbfi_port\":8443}");
    CHECK(last_reply(rig, kBleSession) == kSmallMtuRefusal);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(std::string(rig.product.settings().adsbfi_host) == "opendata.adsb.fi");

    rig.link.drop_link(kBleSession);
    rig.run_ms(50);
    send_config(rig, kUsbSession,
                "{\"command\":\"set\",\"adsbfi_host\":\"" + long_adsb + "\",\"adsbfi_port\":8443}");
    CHECK(last_reply(rig, kUsbSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    send_config(rig, kUsbSession, "{\"command\":\"get\"}");
    const std::string usb_get_raw = rig.link.last_to(kUsbSession);
    CHECK(usb_get_raw.size() > size_t(comms::kSmallestSupportedPayloadBytes));
    CHECK(usb_get_raw.size() <= size_t(skypost::LinkService::kConfigFrameBytes));

    rig.link.drop_link(comms::LinkSessions::kUsbSessionId);
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);
    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    CHECK(last_reply(rig, kBleSession) == kSmallMtuRefusal);
    CHECK(rig.product.link().link_drops() == 0);

    send_config(rig, kBleSession,
                "{\"command\":\"set\",\"ogn_host\":\"\",\"ogn_port\":0,"
                "\"adsbfi_host\":\"\",\"adsbfi_port\":0}");
    REQUIRE(last_reply(rig, kBleSession).find("\"reason\":\"confirm\"") != std::string::npos);
    approve(rig);
    CHECK(last_reply(rig, kBleSession) == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(std::string(rig.product.settings().ogn_host) == "aprs.glidernet.org");
    CHECK(rig.product.settings().ogn_port == 14580);
    CHECK(std::string(rig.product.settings().adsbfi_host) == "opendata.adsb.fi");
    CHECK(rig.product.settings().adsbfi_port == 443);

    send_config(rig, kBleSession, "{\"command\":\"get\"}");
    const std::string reset_get = last_reply(rig, kBleSession);
    CHECK(rig.link.last_to(kBleSession).size() <= size_t(comms::kSmallestSupportedPayloadBytes));
    CHECK(reset_get.find("\"ogn_host\"") == std::string::npos);
    CHECK(reset_get.find("\"ogn_port\"") == std::string::npos);
    CHECK(reset_get.find("\"adsbfi_host\"") == std::string::npos);
    CHECK(reset_get.find("\"adsbfi_port\"") == std::string::npos);
}

TEST_CASE(
    "skypost link: cancelling a standing prompt in the same pass a finished upload lands still "
    "installs it") {
    TBeamRig rig;
    bring_up_with_wifi_about_to_start(rig);
    ask_for_dfu(rig);
    approve(rig);
    REQUIRE(rig.dfu.upload_allowed_published);

    send_config(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"LATER\"}");
    REQUIRE(rig.product.link().prompt() == skypost::PromptKind::Settings);
    settle_prompt(rig);
    rig.contact(true);
    rig.rest(power::kLongPressHoldMs + 100);

    finish_upload(rig, kRequested);
    rig.contact(false);
    rig.run_ms(50);

    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(rig.dfu.swap_requests == 1);
    CHECK(rig.snapshot().update.stage == skypost::UpdateStage::Rebooting);
    rig.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(rig.dfu.triggered == 1);
    CHECK(rig.staging.erases == 0);
}

TEST_CASE(
    "skypost link: a DFU request arriving in the same pass a finished upload lands answers busy "
    "and installs the finished image") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kUsbSession, kDfuRequest);
    REQUIRE(rig.dfu.upload_allowed_published);

    rig.link.clear();
    finish_upload(rig, kRequested);
    REQUIRE(rig.link.push_rx(link_frame(events::Endpoint::Config, kUsbSession,
                                        "{\"command\":\"dfu\",\"version\":\"0.5.1+201\"}")));
    rig.run_ms(50);

    CHECK(rig.link.sent.size() >= 2);
    if (rig.link.sent.size() >= 2) {
        CHECK(link_text(rig.link.sent[0].bytes) == config_refusal("busy"));
        CHECK(link_text(rig.link.sent[1].bytes) ==
              "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"install\"}");
    }
    CHECK(rig.dfu.swap_requests == 1);
    CHECK(rig.snapshot().update.stage == skypost::UpdateStage::Rebooting);
    rig.rest(skypost::Station::kRebootSettleMs + 100);
    CHECK(rig.dfu.triggered == 1);
}
