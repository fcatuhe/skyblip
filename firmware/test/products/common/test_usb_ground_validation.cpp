#include <string>

#include "core/comms/link_sessions.h"
#include "core/crypto/ed25519.h"
#include "core/events/link.h"
#include "core/identity/messages.h"
#include "doctest/doctest.h"
#include "products/common/services/config_service.h"
#include "test/support/activation_vectors.h"
#include "test/support/bravo_rig.h"
#include "test/support/config_frame.h"
#include "test/support/product_rig.h"
#include "test/support/skypost_rig.h"
#include "test/support/trust_browser.h"

using namespace skyblip;

namespace {

constexpr uint16_t kBleSession = 1;
constexpr uint16_t kUsbSession = comms::LinkSessions::kUsbSessionId;
constexpr uint16_t kChromePayloadBytes = 495;
constexpr uint16_t kPairTag = 0x3F2A;

const crypto::Ed25519::Seed kBrowserSeed{0x77, 1, 2, 3};
const identity::Nonce kBrowserNonce{9, 8, 7, 6, 5};
const identity::Nonce kStationUnitNonce{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
const identity::Nonce kStationServerNonce{21, 22, 23, 24, 25, 26, 27, 28,
                                          29, 30, 31, 32, 33, 34, 35, 36};

std::string last_config_reply(const platform::host::Link& link, uint16_t session_id,
                              size_t before) {
    std::string answer;
    for (size_t i = before; i < link.sent.size(); i++) {
        if (link.sent[i].endpoint != events::Endpoint::Config || link.sent[i].session != session_id)
            continue;
        const std::string text = link_text(link.sent[i].bytes);
        if (text.rfind("{\"command\":\"status\"", 0) != 0 &&
            text.rfind("{\"command\":\"station_status\"", 0) != 0)
            answer = text;
    }
    return answer;
}

template <class RigType>
std::string exchange_go_or_bravo(RigType& rig, uint16_t session_id, const std::string& json,
                                 events::Endpoint endpoint = events::Endpoint::Config) {
    const size_t before = rig.platform.link().sent.size();
    REQUIRE(rig.platform.link().push_rx(link_frame(endpoint, session_id, json.c_str())));
    rig.run_for(200);
    return last_config_reply(rig.platform.link(), session_id, before);
}

std::string exchange_station(TBeamRig& rig, uint16_t session_id, const std::string& json) {
    const size_t before = rig.link.sent.size();
    REQUIRE(rig.link.push_rx(link_frame(events::Endpoint::Config, session_id, json.c_str())));
    rig.run_ms(50);
    return last_config_reply(rig.link, session_id, before);
}

std::string prove_browser_go_or_bravo(Rig& rig, uint16_t session_id) {
    rig.platform.random().queue(kBrowserNonce);
    (void)exchange_go_or_bravo(rig, session_id, "{\"command\":\"browser_challenge\"}");
    return exchange_go_or_bravo(rig, session_id,
                                trust_browser(kBrowserSeed, kBrowserNonce, "USB Chrome"));
}

std::string prove_browser_bravo(BravoRig& rig, uint16_t session_id) {
    rig.platform.random().queue(kBrowserNonce);
    (void)exchange_go_or_bravo(rig, session_id, "{\"command\":\"browser_challenge\"}");
    return exchange_go_or_bravo(rig, session_id,
                                trust_browser(kBrowserSeed, kBrowserNonce, "USB Chrome"));
}

std::string prove_browser_station(TBeamRig& rig, uint16_t session_id) {
    rig.random.queue(kBrowserNonce);
    (void)exchange_station(rig, session_id, "{\"command\":\"browser_challenge\"}");
    return exchange_station(rig, session_id,
                            trust_browser(kBrowserSeed, kBrowserNonce, "USB Chrome"));
}

std::string station_register_json() {
    const crypto::Ed25519::Signature sig = crypto::Ed25519::sign(
        platform::host::Identity::kTestServerSeed,
        identity::register_message(kStationUnitNonce, kStationServerNonce).bytes());
    return "{\"command\":\"register\",\"server_nonce\":\"" +
           hex_text(ConstByteSpan(kStationServerNonce.data(), kStationServerNonce.size())) +
           "\",\"signature\":\"" + hex_text(ConstByteSpan(sig.data(), sig.size())) + "\"}";
}

}

TEST_CASE(
    "ground usb validation: Go validates ground set, dfu, register and pair over USB without "
    "enrolling a browser" *
    doctest::test_suite("main")) {
    Rig rig{platform::host::Platform::kFullyFitted, std::nullopt};
    ActivationVectors vectors;
    rig.platform.dfu().running_version_valid = true;
    rig.platform.dfu().running_image_version = ports::ImageVersion{0, 3, 0, 1234};
    rig.platform.link().declare_payload_bytes(kChromePayloadBytes);
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(500);

    common::ConfigService& config = rig.product.config_link().config();
    config.set_flight_state(flight::FlightState::Ground);
    rig.platform.link().raise_wired_link();
    rig.run_for(50);

    REQUIRE(prove_browser_go_or_bravo(rig, kUsbSession) == config_refusal("untrusted"));

    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"set\",\"units\":\"metric\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(config.pending() == common::Pending::None);
    CHECK(rig.product.settings().units == go::Units::Metric);
    CHECK(config.trusted_browsers().count() == 0);

    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.4.0+1\"}") ==
          config_acknowledgement(true, "dfu"));
    CHECK(config.pending() == common::Pending::None);
    CHECK(config.upload_allowed());
    CHECK(config.trusted_browsers().count() == 0);

    rig.platform.random().queue(vectors.bytes<16>("unit_nonce"));
    (void)exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"challenge\"}");
    const std::string reg = exchange_go_or_bravo(
        rig, kUsbSession,
        "{\"command\":\"register\",\"server_nonce\":\"" + vectors.text("server_nonce") +
            "\",\"signature\":\"" + vectors.text("register_signature") + "\"}");
    CHECK(reg.rfind("{\"command\":\"registration\"", 0) == 0);
    CHECK(config.pending() == common::Pending::None);
    CHECK(config.trusted_browsers().count() == 0);

    CHECK(exchange_go_or_bravo(rig, kUsbSession,
                               "{\"command\":\"pair\",\"tag\":" + std::to_string(kPairTag) + "}") ==
          config_acknowledgement(true, "pair"));
    CHECK(config.pending() == common::Pending::None);
    CHECK(config.trusted_browsers().count() == 0);

    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"browsers\",\"index\":0}") ==
          config_refusal("untrusted"));
}

TEST_CASE(
    "ground usb validation: Go keeps button required for destructive commands, airborne states "
    "and BLE peers even with USB attached" *
    doctest::test_suite("main")) {
    Rig rig{platform::host::Platform::kFullyFitted, std::nullopt};
    rig.platform.dfu().running_version_valid = true;
    rig.platform.dfu().running_image_version = ports::ImageVersion{0, 3, 0, 1234};
    rig.platform.link().declare_payload_bytes(kChromePayloadBytes);
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(500);

    common::ConfigService& config = rig.product.config_link().config();
    config.set_flight_state(flight::FlightState::Ground);
    rig.platform.link().raise_wired_link();
    rig.run_for(50);

    for (const char* cmd : {"{\"command\":\"recovery\"}", "{\"command\":\"power_off\"}"}) {
        CAPTURE(cmd);
        const std::string reply = exchange_go_or_bravo(rig, kUsbSession, cmd);
        CHECK(reply.find("\"pending\":true") != std::string::npos);
        CHECK(config.pending() != common::Pending::None);
        rig.platform.link().drop_link(kUsbSession);
        rig.run_for(50);
        rig.platform.link().raise_wired_link();
        rig.run_for(50);
    }

    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"erase\",\"log\":\"flights\"}",
                               events::Endpoint::Log)
              .find("\"pending\":true") != std::string::npos);
    CHECK(config.pending() == common::Pending::EraseLog);
    rig.platform.link().drop_link(kUsbSession);
    rig.run_for(50);

    rig.platform.link().raise_wired_link();
    rig.platform.link().raise_link(kBleSession);
    rig.run_for(50);
    CHECK(exchange_go_or_bravo(rig, kBleSession, "{\"command\":\"set\",\"units\":\"metric\"}")
              .find("\"reason\":\"confirm\"") != std::string::npos);
    CHECK(config.pending() == common::Pending::Set);
    rig.platform.link().drop_link(kBleSession);
    rig.run_for(50);

    rig.seconds(6, 25000, 900);
    REQUIRE(config.flight_state() == flight::FlightState::Airborne);
    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"set\",\"units\":\"metric\"}") ==
          config_refusal("in_flight"));
    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.4.0+1\"}") ==
          config_refusal("in_flight"));
    CHECK(exchange_go_or_bravo(rig, kUsbSession,
                               "{\"command\":\"pair\",\"tag\":" + std::to_string(kPairTag) + "}") ==
          config_refusal("in_flight"));

    ActivationVectors vectors;
    rig.platform.random().queue(vectors.bytes<16>("unit_nonce"));
    (void)exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"challenge\"}");
    const std::string aloft_reg = exchange_go_or_bravo(
        rig, kUsbSession,
        "{\"command\":\"register\",\"server_nonce\":\"" + vectors.text("server_nonce") +
            "\",\"signature\":\"" + vectors.text("register_signature") + "\"}");
    CHECK(aloft_reg.find("\"reason\":\"confirm_register\"") != std::string::npos);
    CHECK(config.pending() == common::Pending::Register);
    CHECK_FALSE(config.prompt_trusts_browser());
}

TEST_CASE(
    "ground usb validation: Bravo validates ground set, dfu and pair over USB without enrolling a "
    "browser or authorizing BLE" *
    doctest::test_suite("main")) {
    BravoRig rig;
    rig.platform.dfu().running_version_valid = true;
    rig.platform.dfu().running_image_version = ports::ImageVersion{0, 3, 0, 1234};
    rig.platform.link().declare_payload_bytes(kChromePayloadBytes);
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(200);

    common::ConfigService& config = rig.product.config_link().config();
    config.set_flight_state(flight::FlightState::Ground);
    rig.platform.link().raise_wired_link();
    rig.run_for(50);

    REQUIRE(prove_browser_bravo(rig, kUsbSession) == config_refusal("untrusted"));

    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"set\",\"alarm\":\"soft\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(config.pending() == common::Pending::None);
    CHECK(rig.product.settings().alarm == bravo::Alarm::Soft);
    CHECK(config.trusted_browsers().count() == 0);

    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.4.0+1\"}") ==
          config_acknowledgement(true, "dfu"));
    CHECK(config.pending() == common::Pending::None);
    CHECK(config.upload_allowed());
    CHECK(config.trusted_browsers().count() == 0);

    CHECK(exchange_go_or_bravo(rig, kUsbSession,
                               "{\"command\":\"pair\",\"tag\":" + std::to_string(kPairTag) + "}") ==
          config_acknowledgement(true, "pair"));
    CHECK(config.pending() == common::Pending::None);
    CHECK(config.trusted_browsers().count() == 0);

    for (const char* cmd : {"{\"command\":\"recovery\"}", "{\"command\":\"power_off\"}"}) {
        CAPTURE(cmd);
        CHECK(exchange_go_or_bravo(rig, kUsbSession, cmd).find("\"pending\":true") !=
              std::string::npos);
        CHECK(config.pending() != common::Pending::None);
        rig.platform.link().drop_link(kUsbSession);
        rig.run_for(50);
        rig.platform.link().raise_wired_link();
        rig.run_for(50);
    }
    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"erase\",\"log\":\"flights\"}",
                               events::Endpoint::Log)
              .find("\"pending\":true") != std::string::npos);
    CHECK(config.pending() == common::Pending::EraseLog);
    rig.platform.link().drop_link(kUsbSession);
    rig.run_for(50);
    rig.platform.link().raise_wired_link();
    rig.run_for(50);

    rig.platform.link().raise_link(kBleSession);
    rig.run_for(50);
    CHECK(exchange_go_or_bravo(rig, kBleSession, "{\"command\":\"set\",\"alarm\":\"loud\"}")
              .find("\"reason\":\"confirm\"") != std::string::npos);
    CHECK(config.pending() == common::Pending::Set);
    rig.platform.link().drop_link(kBleSession);
    rig.run_for(50);
    rig.platform.link().raise_link(kBleSession);
    rig.run_for(50);
    CHECK(exchange_go_or_bravo(rig, kBleSession,
                               "{\"command\":\"pair\",\"tag\":" + std::to_string(kPairTag) + "}") ==
          config_refusal("untrusted"));
    rig.platform.link().drop_link(kBleSession);
    rig.run_for(50);

    rig.seconds_with_fix(6, 25000);
    REQUIRE(config.flight_state() == flight::FlightState::Airborne);
    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"set\",\"alarm\":\"loud\"}") ==
          config_refusal("in_flight"));
    CHECK(exchange_go_or_bravo(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.4.0+1\"}") ==
          config_refusal("in_flight"));
    CHECK(exchange_go_or_bravo(rig, kUsbSession,
                               "{\"command\":\"pair\",\"tag\":" + std::to_string(kPairTag) + "}") ==
          config_refusal("in_flight"));
}

TEST_CASE(
    "ground usb validation: skyPost validates set, dfu and register over USB without enrolling a "
    "browser or authorizing BLE" *
    doctest::test_suite("main")) {
    TBeamRig rig{std::nullopt};
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    REQUIRE(prove_browser_station(rig, kUsbSession) == config_refusal("untrusted"));

    CHECK(exchange_station(rig, kUsbSession, "{\"command\":\"set\",\"station_name\":\"USB-OK\"}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(rig.product.link().config().trusted_browsers().count() == 0);

    CHECK(exchange_station(rig, kUsbSession, "{\"command\":\"dfu\",\"version\":\"0.5.0+200\"}") ==
          config_acknowledgement(true, "dfu"));
    CHECK(rig.product.link().upload_allowed());
    CHECK(rig.product.link().config().trusted_browsers().count() == 0);

    rig.random.queue(kStationUnitNonce);
    (void)exchange_station(rig, kUsbSession, "{\"command\":\"challenge\"}");
    CHECK(exchange_station(rig, kUsbSession, station_register_json())
              .rfind("{\"command\":\"registration\"", 0) == 0);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::None);
    CHECK(rig.product.link().config().trusted_browsers().count() == 0);

    rig.link.drop_link(kUsbSession);
    rig.run_ms(50);
    rig.link.raise_usb_link();
    rig.link.raise_link(kBleSession);
    rig.run_ms(50);

    REQUIRE(prove_browser_station(rig, kBleSession) == config_refusal("untrusted"));
    CHECK(exchange_station(rig, kBleSession, "{\"command\":\"set\",\"station_name\":\"BLE-ASK\"}")
              .find("\"reason\":\"confirm\"") != std::string::npos);
    CHECK(rig.product.link().prompt() == skypost::PromptKind::Settings);
}
