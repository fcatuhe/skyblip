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
    REQUIRE_FALSE(rig.product.activation().activated());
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
    CHECK(rig.product.activation().activated());
    CHECK(rig.product.activation().serial() == kStationSerial);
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
    CHECK_FALSE(rig.product.activation().activated());
}

TEST_CASE("skypost link: USB DFU opens upload window immediately and installs staged image") {
    TBeamRig rig;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    send_config(rig, kUsbSession, "{\"command\":\"update\"}");
    CHECK(last_reply(rig, kUsbSession).find("\"command\":\"update\"") != std::string::npos);
    CHECK(last_reply(rig, kUsbSession).find("\"image\":\"confirmed\"") != std::string::npos);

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
    dev.settings.production_key = false;
    dev.bring_up();
    dev.link.raise_usb_link();
    dev.run_ms(50);
    send_config(dev, kUsbSession, "{\"command\":\"set\",\"station_name\":\"PROD-UPGRADE\"}");
    REQUIRE(last_reply(dev, kUsbSession) ==
            "{\"command\":\"acknowledgement\",\"acknowledge\":true}");

    TBeamRig prod;
    prod.settings.production_key = true;
    uint8_t blob[skypost::kSettingsBlobBytes];
    size_t blob_bytes = 0;
    REQUIRE(is_ok(
        dev.key_value.read(skypost::LinkService::kSettingsKey, blob, sizeof(blob), blob_bytes)));
    REQUIRE(is_ok(prod.key_value.write(skypost::LinkService::kSettingsKey, blob, blob_bytes)));
    prod.boot();
    CHECK(prod.product.settings().production_key);
    CHECK(std::string(prod.product.settings().station_name) == "PROD-UPGRADE");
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
