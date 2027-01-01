#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "boards/heltec/wifi_lora_32_v4/profile.h"
#include "boards/lilygo/t_beam_supreme/profile.h"
#include "core/comms/identity_frames.h"
#include "core/dfu/image.h"
#include "core/dfu/product_check.h"
#include "core/settings/address.h"
#include "core/util/cbor.h"
#include "doctest/doctest.h"
#include "products/skypost/minute_count.h"
#include "products/skypost/product.h"
#include "products/skypost/services/gnss.h"
#include "products/skypost/services/uplink.h"
#include "products/skypost/settings.h"
#include "products/skypost/state.h"
#include "protocols/adsl/uplink.h"
#include "protocols/common/little_endian.h"
#include "test/support/dfu_tlv.h"
#include "test/support/skypost_rig.h"

using namespace skyblip;
using skypost::RelayStatusReason;
using skypost::UpdateStage;

namespace {

using HeltecRig = SkypostRig<boards::wifi_lora_32_v4::BoardProfile>;

constexpr uint32_t kDayS = 86400;
constexpr ports::ImageVersion kNewer{0, 5, 0, 120};
constexpr ports::ImageVersion kOlder{0, 3, 9, 90};
constexpr uint32_t kQuarterHourMs = 900000;
constexpr uint32_t kDayMs = kDayS * 1000;
constexpr dfu::ImageClass kGoClass{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
                                   0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11};

skypost::StationSnapshot relaying_snapshot() {
    skypost::StationSnapshot snapshot{};
    snapshot.gnss.pps_locked = true;
    snapshot.station.activated = true;
    snapshot.feed.wifi.status = ports::WifiStatus::Connected;
    snapshot.feed.ogn_connected = true;
    snapshot.list.fresh = true;
    snapshot.relay.aircraft = 3;
    return snapshot;
}

template <class SomeRig>
void glider_seconds(SomeRig& rig, int count) {
    for (int i = 0; i < count; i++) rig.glider_second();
}

void boot_as_main_does(TBeamRig& rig) {
    uint8_t blob[skypost::kSettingsBlobBytes];
    const size_t bytes = skypost::to_blob(rig.settings, blob, sizeof(blob));
    REQUIRE(is_ok(rig.key_value.write(skypost::LinkService::kSettingsKey, blob, bytes)));
    rig.settings = skypost::Settings{};
    rig.boot();
}

template <class SomeRig>
void relays_what_it_hears(SomeRig& rig) {
    constexpr int kPllStepHz = 1;
    rig.bring_up();
    CHECK(rig.applied);
    CHECK(rig.product.status() == RelayStatusReason::IdleNoAircraft);
    CHECK(rig.on_air.empty());
    glider_seconds(rig, 5);
    CHECK(rig.product.status() == RelayStatusReason::Relaying);
    REQUIRE_FALSE(rig.on_air.empty());
    CHECK(rig.snapshot().relay.packets_sent == rig.on_air.size());
    CHECK(rig.snapshot().relay.missed == 0);
    CHECK(std::abs(static_cast<int>(rig.chip.frequency_hz) - static_cast<int>(adsl::kOBandHz)) <=
          kPllStepHz);
    CHECK(rig.product.may_feed_watchdog());
}

std::vector<adsl::Packet> decoded(const AirBurst& burst) {
    const size_t header = adsl::kUplinkPreambleChips / 8 + sizeof(adsl::kUplinkSync);
    adsl::Packet traffic[adsl::kUplinkMaxTargets];
    adsl::UplinkStatistics statistics{};
    REQUIRE(burst.chips.size() > header);
    REQUIRE(adsl::Uplink{}.decode(burst.chips.data() + header, burst.chips.size() - header, traffic,
                                  adsl::kUplinkMaxTargets, statistics) == wire::Status::Ok);
    return {traffic, traffic + statistics.targets};
}

std::string numbered_glider(const TBeamRig& rig, int number) {
    std::string line = rig.glider(1, 20000 * (number + 1));
    char id[] = "DD0000";
    id[4] = static_cast<char>('0' + number / 10);
    id[5] = static_cast<char>('0' + number % 10);
    line.replace(line.find("id06") + 4, 6, id);
    return line;
}

}

TEST_CASE("skypost status: the screen names the first reason in its order, and only that one" *
          doctest::test_suite("main")) {
    skypost::StationSnapshot snapshot = relaying_snapshot();
    CHECK(relay_status(snapshot) == RelayStatusReason::Relaying);
    snapshot.relay.aircraft = 0;
    CHECK(relay_status(snapshot) == RelayStatusReason::IdleNoAircraft);
    snapshot.list.fresh = false;
    CHECK(relay_status(snapshot) == RelayStatusReason::TxOffListOld);
    snapshot.feed.ogn_connected = false;
    CHECK(relay_status(snapshot) == RelayStatusReason::NoFeedSource);
    snapshot.feed.wifi.status = ports::WifiStatus::Connecting;
    CHECK(relay_status(snapshot) == RelayStatusReason::NoFeedNoWifi);
    snapshot.relay.airtime_left = false;
    CHECK(relay_status(snapshot) == RelayStatusReason::TxOffAirtime);
    snapshot.station.activated = false;
    CHECK(relay_status(snapshot) == RelayStatusReason::TxOffNotActivated);
    snapshot.gnss.pps_locked = false;
    CHECK(relay_status(snapshot) == RelayStatusReason::TxOffNoPps);
    snapshot.power.battery_flat = true;
    CHECK(relay_status(snapshot) == RelayStatusReason::OffBatteryFlat);
}

TEST_CASE("skypost status: each reason reads as the plan words it") {
    using skypost::FeedSource;
    const struct {
        RelayStatusReason reason;
        const char* text;
    } rows[] = {
        {RelayStatusReason::OffBatteryFlat, "OFF battery flat"},
        {RelayStatusReason::TxOffNoPps, "TX OFF no PPS"},
        {RelayStatusReason::TxOffNotActivated, "TX OFF not activated"},
        {RelayStatusReason::TxOffAirtime, "TX OFF airtime"},
        {RelayStatusReason::NoFeedNoWifi, "NO FEED no Wi-Fi"},
        {RelayStatusReason::NoFeedSource, "NO FEED OGN"},
        {RelayStatusReason::TxOffListOld, "TX OFF list old"},
        {RelayStatusReason::IdleNoAircraft, "IDLE no aircraft"},
        {RelayStatusReason::Relaying, "RELAYING"},
    };
    for (const auto& row : rows) {
        CAPTURE(row.text);
        CHECK(std::strcmp(status_text(row.reason, FeedSource::Ogn), row.text) == 0);
        const char* heading = status_heading(row.reason);
        CHECK(std::strncmp(row.text, heading, std::strlen(heading)) == 0);
    }
    CHECK(std::strcmp(status_text(RelayStatusReason::NoFeedSource, FeedSource::Both),
                      "NO FEED feed") == 0);
}

TEST_CASE("skypost: a station with a feed, a list and PPS relays on either board" *
          doctest::test_suite("main")) {
    TBeamRig t_beam;
    relays_what_it_hears(t_beam);
    HeltecRig heltec;
    relays_what_it_hears(heltec);
}

TEST_CASE("skypost: the power each board is asked for follows its ceiling and its antenna") {
    TBeamRig t_beam;
    t_beam.bring_up();
    CHECK(int(t_beam.snapshot().relay.conducted_dbm) == 22);
    CHECK(t_beam.snapshot().relay.erp_centi_dbm == 2350);
    HeltecRig heltec;
    heltec.bring_up();
    CHECK(int(heltec.snapshot().relay.conducted_dbm) == 25);
    CHECK(heltec.snapshot().relay.erp_centi_dbm == 2650);
}

TEST_CASE("skypost uplink: the chip is keyed at the power the antenna settings allow" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    rig.glider_second();
    REQUIRE(rig.on_air.size() == 1);
    CHECK(int(rig.chip.tx_power_dbm) == 22);

    TBeamRig high_gain;
    high_gain.settings.antenna_gain_centi_dbd = 900;
    high_gain.bring_up();
    high_gain.glider_second();
    REQUIRE(high_gain.on_air.size() == 1);
    CHECK(int(high_gain.chip.tx_power_dbm) == 18);
}

TEST_CASE("skypost uplink: the station defers above the O band threshold of its own antenna" *
          doctest::test_suite("main")) {
    CHECK(platform::band_o_cca_threshold_centi_dbm(200, 50) == -8452);
    TBeamRig clear;
    clear.bring_up();
    clear.chip.rssi_dbm = -85;
    clear.glider_second();
    CHECK(clear.on_air.size() == 1);
    TBeamRig busy;
    busy.bring_up();
    busy.chip.rssi_dbm = -84;
    busy.glider_second();
    CHECK(busy.on_air.empty());
    CHECK(busy.snapshot().relay.deferrals > 0);
}

TEST_CASE("skypost uplink: every burst starts and ends inside 210 to 435 ms" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    for (int second = 0; second < 6; second++) {
        for (int i = 0; i < 40; i++) rig.ogn.deliver(numbered_glider(rig, i));
        rig.second();
    }
    REQUIRE(rig.on_air.size() >= 8);
    for (const AirBurst& burst : rig.on_air) {
        CAPTURE(burst.phase_ms);
        CHECK(burst.phase_ms >= timing::kGroundEmitStartMs);
        CHECK(burst.phase_ms * 1000 + static_cast<int>(adsl::kUplinkBurstUs) <=
              timing::kGroundEmitEndMs * 1000);
    }
}

TEST_CASE("skypost uplink: 40 aircraft go out in 4 packets a second, 10 to 50 ms apart" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    for (int i = 0; i < 40; i++) rig.ogn.deliver(numbered_glider(rig, i));
    rig.run_ms(5);
    rig.on_air.clear();
    rig.second();
    REQUIRE(rig.on_air.size() == skypost::UplinkService::kMaxPacketsPerSecond);
    std::vector<uint32_t> addresses;
    for (size_t i = 0; i < rig.on_air.size(); i++) {
        for (const adsl::Packet& packet : decoded(rig.on_air[i]))
            addresses.push_back(packet.address());
        if (i == 0) continue;
        const int gap_us = (rig.on_air[i].phase_ms - rig.on_air[i - 1].phase_ms) * 1000 -
                           static_cast<int>(adsl::kUplinkBurstUs);
        CHECK(gap_us >= 9000);
        CHECK(gap_us <= 53000);
    }
    std::sort(addresses.begin(), addresses.end());
    CHECK(addresses.size() == 40);
    CHECK(std::unique(addresses.begin(), addresses.end()) == addresses.end());
    CHECK(rig.snapshot().relay.packets_per_min == 4);
}

TEST_CASE("skypost uplink: a busy channel defers the packet and it still leaves in the window") {
    TBeamRig rig;
    rig.bring_up();
    rig.chip.rssi_dbm = -50;
    rig.ogn.deliver(rig.glider());
    while (rig.snapshot().relay.deferrals == 0) rig.run_ms(5);
    rig.chip.rssi_dbm = -110;
    rig.run_ms(300);
    CHECK(rig.snapshot().relay.deferrals >= 1);
    REQUIRE(rig.on_air.size() == 1);
    CHECK(rig.on_air[0].phase_ms * 1000 + static_cast<int>(adsl::kUplinkBurstUs) <=
          timing::kGroundEmitEndMs * 1000);
}

TEST_CASE("skypost uplink: a channel that stays busy keeps the station silent") {
    TBeamRig rig;
    rig.bring_up();
    rig.chip.rssi_dbm = -50;
    glider_seconds(rig, 5);
    CHECK(rig.on_air.empty());
    CHECK(rig.snapshot().relay.deferrals > 0);
    CHECK(rig.snapshot().relay.airtime_permille == 0);
}

TEST_CASE("skypost uplink: without PPS nothing is sent, and the screen says so" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.pps = false;
    rig.bring_up();
    glider_seconds(rig, 5);
    CHECK(rig.on_air.empty());
    CHECK(rig.product.status() == RelayStatusReason::TxOffNoPps);
    rig.pps = true;
    glider_seconds(rig, 5);
    CHECK_FALSE(rig.on_air.empty());
    rig.pps = false;
    rig.on_air.clear();
    glider_seconds(rig, 3);
    CHECK(rig.on_air.empty());
}

TEST_CASE("skypost uplink: a station that is not activated never transmits" *
          doctest::test_suite("main")) {
    TBeamRig rig{std::nullopt};
    rig.bring_up();
    glider_seconds(rig, 5);
    CHECK(rig.on_air.empty());
    CHECK(rig.product.status() == RelayStatusReason::TxOffNotActivated);
    CHECK(rig.snapshot().station.slug[0] == '\0');
    CHECK(rig.snapshot().station.address == 0);
}

namespace {

template <class Build>
std::string usb_exchange(TBeamRig& rig, Build&& build) {
    events::RxFrame frame{};
    frame.session_id = comms::LinkSessions::kUsbSessionId;
    frame.endpoint = events::Endpoint::Config;
    cbor::Writer writer(frame.data.data(), static_cast<int>(frame.data.size()));
    build(writer);
    const int length = writer.finish();
    REQUIRE(length > 0);
    frame.bytes = static_cast<uint16_t>(length);
    const int before =
        rig.link.count_to(comms::LinkSessions::kUsbSessionId, events::Endpoint::Config);
    rig.link.push_rx(frame);
    rig.run_ms(50);
    REQUIRE(rig.link.count_to(comms::LinkSessions::kUsbSessionId, events::Endpoint::Config) >
            before);
    return rig.link.last_to(comms::LinkSessions::kUsbSessionId);
}

cbor::Reader reader_of(const std::string& bytes) {
    return cbor::Reader(
        ConstByteSpan(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()));
}

identity::Nonce usb_challenge(TBeamRig& rig) {
    const std::string raw = usb_exchange(
        rig, [](cbor::Writer& w) { w.add_code(link::kCommandKey, link::Command::Challenge); });
    const cbor::Reader ch = reader_of(raw);
    REQUIRE(ch.valid());
    identity::Nonce nonce{};
    REQUIRE(ch.read_bytes(link::challenge_key::kNonce, ByteSpan(nonce)) == Status::Ok);
    return nonce;
}

std::string usb_unlock(TBeamRig& rig, const identity::UnlockCode& code) {
    return usb_exchange(rig, [&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Unlock);
        w.add_unsigned(link::unlock_key::kSerial, code.serial);
        w.add_bytes(link::unlock_key::kSignature, ConstByteSpan(code.signature));
    });
}

}

TEST_CASE(
    "skypost activation: a station unlocks with a server-signed Ed25519 code and identifies as "
    "skypost deck" *
    doctest::test_suite("main")) {
    TBeamRig rig{std::nullopt};
    rig.dfu.release = true;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);
    CHECK_FALSE(rig.snapshot().station.activated);
    CHECK(rig.product.link().product() == dfu::Product::Skypost);
    CHECK(rig.product.link().variant() == identity::Variant::Deck);

    const std::string ch_raw = usb_exchange(
        rig, [](cbor::Writer& w) { w.add_code(link::kCommandKey, link::Command::Challenge); });
    const cbor::Reader ch = reader_of(ch_raw);
    REQUIRE(ch.valid());
    identity::Nonce unit_nonce{};
    identity::ServerKeyId server_key_id{};
    REQUIRE(ch.read_bytes(link::challenge_key::kNonce, ByteSpan(unit_nonce)) == Status::Ok);
    REQUIRE(ch.read_bytes(link::challenge_key::kServerKeyId, ByteSpan(server_key_id)) ==
            Status::Ok);
    CHECK(server_key_id == identity::server_key_id(platform::host::Identity::kTestServerKey));

    const identity::Nonce server_nonce{0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
                                       0x90, 0xa0, 0xb0, 0xc0, 0xd0, 0xe0, 0xf0, 0x01};
    const crypto::Ed25519::Signature register_sig =
        crypto::Ed25519::sign(platform::host::Identity::kTestServerSeed,
                              identity::register_message(unit_nonce, server_nonce).bytes());
    const std::string reg_raw = usb_exchange(rig, [&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Register);
        w.add_bytes(link::register_key::kServerNonce, ConstByteSpan(server_nonce));
        w.add_bytes(link::register_key::kSignature, ConstByteSpan(register_sig));
    });
    const cbor::Reader reg = reader_of(reg_raw);
    REQUIRE(reg.valid());
    CHECK(reg.read_unsigned(link::registration_key::kProduct).value() ==
          static_cast<uint32_t>(dfu::Product::Skypost));
    CHECK(reg.read_unsigned(link::registration_key::kVariant).value() ==
          static_cast<uint32_t>(identity::Variant::Deck));
    CHECK(reg.read_boolean(link::registration_key::kRelease).value());
    identity::DeviceId device_id{};
    crypto::Ed25519::PublicKey public_key{};
    crypto::Ed25519::Signature reg_sig{};
    char version[dfu::kVersionTextBytes]{};
    REQUIRE(reg.read_bytes(link::registration_key::kDeviceId, ByteSpan(device_id)) == Status::Ok);
    REQUIRE(reg.read_bytes(link::registration_key::kPublicKey, ByteSpan(public_key)) == Status::Ok);
    REQUIRE(reg.read_bytes(link::registration_key::kSignature, ByteSpan(reg_sig)) == Status::Ok);
    REQUIRE(reg.read_text(link::registration_key::kVersion, version, sizeof(version)) ==
            Status::Ok);
    CHECK(std::strcmp(version, "0.4.1+100") == 0);
    const uint16_t tag =
        static_cast<uint16_t>(reg.read_unsigned(link::registration_key::kBluetoothTag).value());
    const identity::Message expected_reg = identity::registration_message(
        device_id, public_key, unit_nonce, server_nonce, server_key_id, true,
        static_cast<uint8_t>(dfu::Product::Skypost), static_cast<uint8_t>(identity::Variant::Deck),
        tag, version);
    CHECK(crypto::Ed25519::verify(reg_sig, public_key, expected_reg.bytes()));

    const identity::UnlockCode code = platform::host::Identity::unlock_code_for(0x0042, unit_nonce);
    const std::string ack_raw = usb_unlock(rig, code);
    const cbor::Reader ack = reader_of(ack_raw);
    REQUIRE(ack.valid());
    CHECK(ack.read_boolean(link::acknowledgement_key::kAcknowledge).value());
    CHECK(rig.snapshot().station.activated);
    CHECK(rig.snapshot().station.address == 0x000042);
    CHECK(std::strcmp(rig.snapshot().station.slug, "post-000042") == 0);
    CHECK(rig.identity.writes == 1);

    glider_seconds(rig, 3);
    CHECK_FALSE(rig.on_air.empty());

    const std::string att_raw = usb_exchange(rig, [&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Attest);
        w.add_bytes(link::attest_key::kServerNonce, ConstByteSpan(server_nonce));
    });
    const cbor::Reader att = reader_of(att_raw);
    REQUIRE(att.valid());
    CHECK(att.read_unsigned(link::attestation_key::kProduct).value() ==
          static_cast<uint32_t>(dfu::Product::Skypost));
    CHECK(att.read_unsigned(link::attestation_key::kVariant).value() ==
          static_cast<uint32_t>(identity::Variant::Deck));
    crypto::Ed25519::Signature att_sig{};
    REQUIRE(att.read_bytes(link::attestation_key::kSignature, ByteSpan(att_sig)) == Status::Ok);
    const identity::Message expected_att = identity::attestation_message(
        device_id, public_key, server_nonce, true, static_cast<uint8_t>(dfu::Product::Skypost),
        static_cast<uint8_t>(identity::Variant::Deck), version);
    CHECK(crypto::Ed25519::verify(att_sig, public_key, expected_att.bytes()));
}

TEST_CASE("skypost activation: forged codes, consumed nonces and expired challenges are refused" *
          doctest::test_suite("main")) {
    TBeamRig forged_boot{0x0042};
    forged_boot.identity.stored_unlock_code->signature[0] ^= 1;
    forged_boot.bring_up();
    CHECK_FALSE(forged_boot.snapshot().station.activated);
    glider_seconds(forged_boot, 3);
    CHECK(forged_boot.on_air.empty());

    TBeamRig rig{std::nullopt};
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);
    const identity::Nonce nonce = usb_challenge(rig);

    const identity::Nonce server_nonce{1, 2, 3, 4};
    crypto::Ed25519::Signature bad_sig{};
    const std::string bad_reg_raw = usb_exchange(rig, [&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Register);
        w.add_bytes(link::register_key::kServerNonce, ConstByteSpan(server_nonce));
        w.add_bytes(link::register_key::kSignature, ConstByteSpan(bad_sig));
    });
    const cbor::Reader bad_reg = reader_of(bad_reg_raw);
    CHECK_FALSE(bad_reg.read_boolean(link::acknowledgement_key::kAcknowledge).value());
    CHECK(bad_reg.read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::BadSignature));

    const identity::UnlockCode valid_code =
        platform::host::Identity::unlock_code_for(0x0042, nonce);
    identity::UnlockCode bad_code = valid_code;
    bad_code.signature[0] ^= 1;
    const std::string bad_unlock_raw = usb_unlock(rig, bad_code);
    CHECK(reader_of(bad_unlock_raw).read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::BadSignature));
    const std::string consumed_raw = usb_unlock(rig, valid_code);
    CHECK(reader_of(consumed_raw).read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::NoSession));
    CHECK_FALSE(rig.snapshot().station.activated);

    const identity::Nonce expiring = usb_challenge(rig);
    rig.rest(comms::IdentityLink::kNonceForgetMs);
    const identity::UnlockCode late_code =
        platform::host::Identity::unlock_code_for(0x0042, expiring);
    const std::string late_raw = usb_unlock(rig, late_code);
    CHECK(reader_of(late_raw).read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::NoSession));
    CHECK_FALSE(rig.snapshot().station.activated);
}

TEST_CASE("skypost activation: a critical cell refuses an unlock without spending the challenge" *
          doctest::test_suite("main")) {
    TBeamRig rig{std::nullopt};
    rig.power.external_power = false;
    rig.power.battery_mv = power::kStationLadder.critical_mv - 10;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.seconds(10);
    REQUIRE(rig.snapshot().power.level == power::PowerLevel::Critical);
    REQUIRE_FALSE(rig.snapshot().power.battery_flat);

    const identity::Nonce nonce = usb_challenge(rig);
    const identity::UnlockCode code = platform::host::Identity::unlock_code_for(0x0042, nonce);
    const std::string low_raw = usb_unlock(rig, code);
    CHECK(reader_of(low_raw).read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::LowPower));
    CHECK(rig.identity.writes == 0);
    CHECK_FALSE(rig.snapshot().station.activated);

    rig.power.external_power = true;
    rig.power.battery_mv = 4000;
    rig.seconds(5);
    const std::string ok_raw = usb_unlock(rig, code);
    CHECK(reader_of(ok_raw).read_boolean(link::acknowledgement_key::kAcknowledge).value());
    CHECK(rig.identity.writes == 1);
    CHECK(rig.snapshot().station.activated);
}

TEST_CASE("skypost activation: an unlocked station stays activated and relays after a reboot" *
          doctest::test_suite("main")) {
    TBeamRig first{std::nullopt};
    first.bring_up();
    first.link.raise_usb_link();
    first.run_ms(50);
    const identity::Nonce nonce = usb_challenge(first);
    const identity::UnlockCode code = platform::host::Identity::unlock_code_for(0x0042, nonce);
    const std::string ok_raw = usb_unlock(first, code);
    REQUIRE(reader_of(ok_raw).read_boolean(link::acknowledgement_key::kAcknowledge).value());
    REQUIRE(first.identity.stored_unlock_code.has_value());

    TBeamRig rebooted{std::nullopt};
    rebooted.identity.stored_unlock_code = first.identity.stored_unlock_code;
    rebooted.bring_up();
    CHECK(rebooted.snapshot().station.activated);
    CHECK(std::strcmp(rebooted.snapshot().station.slug, "post-000042") == 0);
    glider_seconds(rebooted, 3);
    CHECK_FALSE(rebooted.on_air.empty());
}

TEST_CASE(
    "skypost activation: CBOR link frames carry skypost deck through challenge, register, unlock "
    "and attest" *
    doctest::test_suite("main")) {
    TBeamRig rig{std::nullopt};
    rig.dfu.release = true;
    rig.bring_up();
    rig.link.raise_usb_link();
    rig.run_ms(50);

    std::string reply_bytes;
    const auto send = [&](const auto& build) {
        events::RxFrame frame{};
        frame.session_id = comms::LinkSessions::kUsbSessionId;
        frame.endpoint = events::Endpoint::Config;
        cbor::Writer writer(frame.data.data(), static_cast<int>(frame.data.size()));
        build(writer);
        const int length = writer.finish();
        REQUIRE(length > 0);
        frame.bytes = static_cast<uint16_t>(length);
        const int before =
            rig.link.count_to(comms::LinkSessions::kUsbSessionId, events::Endpoint::Config);
        rig.link.push_rx(frame);
        rig.run_ms(50);
        REQUIRE(rig.link.count_to(comms::LinkSessions::kUsbSessionId, events::Endpoint::Config) >
                before);
        reply_bytes = rig.link.last_to(comms::LinkSessions::kUsbSessionId);
        return cbor::Reader(ConstByteSpan(reinterpret_cast<const uint8_t*>(reply_bytes.data()),
                                          reply_bytes.size()));
    };

    const cbor::Reader id =
        send([](cbor::Writer& w) { w.add_code(link::kCommandKey, link::Command::Identity); });
    REQUIRE(id.valid());
    CHECK(id.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::Identity));
    CHECK(id.read_unsigned(link::identity_key::kProduct).value() ==
          static_cast<uint32_t>(dfu::Product::Skypost));
    CHECK(id.read_unsigned(link::identity_key::kVariant).value() ==
          static_cast<uint32_t>(identity::Variant::Deck));

    const cbor::Reader ch =
        send([](cbor::Writer& w) { w.add_code(link::kCommandKey, link::Command::Challenge); });
    REQUIRE(ch.valid());
    identity::Nonce unit_nonce{};
    REQUIRE(ch.read_bytes(link::challenge_key::kNonce, ByteSpan(unit_nonce)) == Status::Ok);

    const identity::Nonce server_nonce{9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5, 6};
    const crypto::Ed25519::Signature register_sig =
        crypto::Ed25519::sign(platform::host::Identity::kTestServerSeed,
                              identity::register_message(unit_nonce, server_nonce).bytes());
    const cbor::Reader reg = send([&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Register);
        w.add_bytes(link::register_key::kServerNonce, ConstByteSpan(server_nonce));
        w.add_bytes(link::register_key::kSignature, ConstByteSpan(register_sig));
    });
    REQUIRE(reg.valid());
    CHECK(reg.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::Registration));
    CHECK(reg.read_unsigned(link::registration_key::kProduct).value() ==
          static_cast<uint32_t>(dfu::Product::Skypost));
    CHECK(reg.read_unsigned(link::registration_key::kVariant).value() ==
          static_cast<uint32_t>(identity::Variant::Deck));

    const identity::UnlockCode code = platform::host::Identity::unlock_code_for(0x0042, unit_nonce);
    const cbor::Reader ack = send([&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Unlock);
        w.add_unsigned(link::unlock_key::kSerial, code.serial);
        w.add_bytes(link::unlock_key::kSignature, ConstByteSpan(code.signature));
    });
    REQUIRE(ack.valid());
    CHECK(ack.read_boolean(link::acknowledgement_key::kAcknowledge).value());
    CHECK(ack.read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::Unlock));
    CHECK(rig.snapshot().station.activated);
    CHECK(std::strcmp(rig.snapshot().station.slug, "post-000042") == 0);

    const cbor::Reader att = send([&](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Attest);
        w.add_bytes(link::attest_key::kServerNonce, ConstByteSpan(server_nonce));
    });
    REQUIRE(att.valid());
    CHECK(att.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::Attestation));
    CHECK(att.read_unsigned(link::attestation_key::kProduct).value() ==
          static_cast<uint32_t>(dfu::Product::Skypost));
    CHECK(att.read_unsigned(link::attestation_key::kVariant).value() ==
          static_cast<uint32_t>(identity::Variant::Deck));

    const cbor::Reader aliased = send([](cbor::Writer& w) {
        w.add_unsigned(link::kCommandKey, 256u + static_cast<uint32_t>(link::Command::Challenge));
    });
    REQUIRE(aliased.valid());
    CHECK(aliased.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::Acknowledgement));
    CHECK(aliased.read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::UnknownCommand));

    const cbor::Reader extra_key = send([](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Challenge);
        w.add_unsigned(9, 1);
    });
    REQUIRE(extra_key.valid());
    CHECK(extra_key.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::Acknowledgement));
    CHECK(extra_key.read_unsigned(link::acknowledgement_key::kReason).value() ==
          static_cast<uint32_t>(link::Reason::Invalid));
}

TEST_CASE("skypost uplink: a radio that does not answer is retried until it does") {
    TBeamRig rig;
    rig.chip.busy_stuck = true;
    rig.bring_up();
    CHECK_FALSE(rig.snapshot().relay.radio_healthy);
    rig.chip.busy_stuck = false;
    rig.seconds(11);
    CHECK(rig.snapshot().relay.radio_healthy);
}

TEST_CASE("skypost feed: the OGN filter is a circle of 30 km, and 100 km in wide mode" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    CHECK(rig.ogn.host == "aprs.glidernet.org");
    CHECK(rig.ogn.port == 14580);
    CHECK(rig.ogn.filter == "r/48.5000/8.5000/30");
    CHECK(rig.adsbfi.connects == 0);
    rig.settings.relay_mode = uplink::RelayMode::Wide;
    REQUIRE(rig.product.apply(rig.settings));
    rig.seconds(1);
    CHECK(rig.ogn.filter == "r/48.5000/8.5000/100");
}

TEST_CASE(
    "skypost settings: a v1 blob from the test OGN port moves to 14580, while v2 keeps 15580") {
    skypost::Settings stored{};
    stored.ogn_port = 15580;
    uint8_t blob[skypost::kLegacySettingsBlobBytes]{};
    REQUIRE(skypost::to_legacy_v2_blob(stored, blob, sizeof(blob)) == sizeof(blob));

    skypost::Settings v2{};
    REQUIRE(skypost::from_legacy_blob(blob, sizeof(blob), v2));
    CHECK(v2.ogn_port == 15580);

    blob[4] = 1;
    skypost::Settings v1{};
    REQUIRE(skypost::from_legacy_blob(blob, sizeof(blob), v1));
    CHECK(v1.ogn_port == 14580);
}

TEST_CASE("skypost feed: adsb.fi is asked every 5 s, one request at a time" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.settings.feed_source = skypost::FeedSource::AdsbFi;
    rig.bring_up();
    CHECK(rig.ogn.connects == 0);
    CHECK(rig.adsbfi.connects == 1);
    CHECK(rig.adsbfi.host == "opendata.adsb.fi");
    CHECK(rig.adsbfi.filter == "/api/v3/lat/48.5000/lon/8.5000/dist/17");
    CHECK(rig.product.status() == RelayStatusReason::NoFeedSource);
    REQUIRE(rig.adsbfi.deliver(
        "{\"ac\":[],\"now\":" + std::to_string(uint64_t{rig.utc_s()} * 1000) + "}"));
    rig.seconds(1);
    CHECK(rig.product.status() == RelayStatusReason::IdleNoAircraft);
    rig.seconds(4);
    CHECK(rig.adsbfi.connects == 2);
    rig.seconds(20);
    CHECK(rig.product.status() == RelayStatusReason::NoFeedSource);
    CHECK(rig.snapshot().feed.last_error == ports::FeedError::TimedOut);
}

TEST_CASE("skypost feed: a keepalive leaves every 10 minutes and a silent server is left") {
    TBeamRig rig;
    rig.bring_up();
    rig.rest(skypost::FeedService::kKeepalivePeriodMs - 5000);
    CHECK(rig.ogn.keepalives == 0);
    CHECK(rig.ogn.connects == 1);
    rig.rest(10000);
    CHECK(rig.ogn.keepalives == 1);
    rig.link_answers = false;
    rig.ogn.drop(ports::FeedError::ClosedByServer);
    rig.rest(5000);
    CHECK(rig.ogn.connects == 2);
    CHECK(rig.snapshot().feed.last_error == ports::FeedError::ClosedByServer);
    rig.rest(8000);
    CHECK(rig.ogn.connects == 3);
    CHECK(rig.snapshot().feed.last_error == ports::FeedError::TimedOut);
    CHECK(rig.product.status() == RelayStatusReason::NoFeedSource);
}

TEST_CASE("skypost feed: a Wi-Fi network that goes away stops the feed, and it comes back") {
    TBeamRig rig;
    rig.bring_up();
    rig.wifi.in_range = false;
    rig.seconds(1);
    CHECK(rig.product.status() == RelayStatusReason::NoFeedNoWifi);
    rig.wifi.in_range = true;
    rig.seconds(2);
    CHECK(rig.product.status() == RelayStatusReason::IdleNoAircraft);
    CHECK(rig.ogn.connects == 2);
}

TEST_CASE("skypost list: an owner who opted out is never on air, and the others are" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.server.not_tracked = signed_not_tracked_list(
        rig.utc_s(), {(uint32_t{adsl::kAddressTableFlarm} << 24) | 0xDD0001});
    rig.bring_up();
    for (int i = 0; i < 6; i++) {
        rig.ogn.deliver(numbered_glider(rig, 0));
        rig.ogn.deliver(numbered_glider(rig, 1));
        rig.second();
    }
    REQUIRE(rig.on_air.size() >= 2);
    for (const AirBurst& burst : rig.on_air)
        for (const adsl::Packet& packet : decoded(burst)) CHECK(packet.address() == 0xDD0000);
}

TEST_CASE("skypost list: without a list nothing is sent" * doctest::test_suite("main")) {
    TBeamRig rig;
    rig.server.reachable = false;
    rig.bring_up();
    glider_seconds(rig, 5);
    CHECK(rig.on_air.empty());
    CHECK(rig.product.status() == RelayStatusReason::TxOffListOld);
    rig.server.reachable = true;
    rig.rest(skypost::FeedService::kListRetryPeriodMs);
    glider_seconds(rig, 3);
    CHECK_FALSE(rig.on_air.empty());
}

TEST_CASE("skypost list: a list another key signed is refused") {
    TBeamRig rig;
    rig.server.not_tracked.back() ^= 1;
    rig.bring_up();
    glider_seconds(rig, 3);
    CHECK_FALSE(rig.snapshot().list.loaded);
    CHECK(rig.on_air.empty());
}

TEST_CASE("skypost list: a station whose list is 8 days old stops relaying" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    glider_seconds(rig, 3);
    CHECK_FALSE(rig.on_air.empty());
    rig.utc_shift_s += 6 * kDayS;
    glider_seconds(rig, 4);
    CHECK(rig.product.status() == RelayStatusReason::Relaying);
    rig.utc_shift_s += 2 * kDayS;
    glider_seconds(rig, 3);
    rig.on_air.clear();
    glider_seconds(rig, 3);
    CHECK(rig.on_air.empty());
    CHECK(rig.product.status() == RelayStatusReason::TxOffListOld);
}

TEST_CASE("skypost power: the cell charges only while its box is known to be 5 to 45 C" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    CHECK(rig.power.charging_enabled());
    CHECK(rig.snapshot().power.charge == power::ChargeCondition::Ok);
    const struct {
        std::optional<int16_t> temperature_dc;
        power::ChargeCondition condition;
    } rows[] = {{40, power::ChargeCondition::TooCold},
                {460, power::ChargeCondition::TooHot},
                {250, power::ChargeCondition::Ok}};
    for (const auto& row : rows) {
        rig.box_temperature_dc = row.temperature_dc;
        rig.seconds(3);
        CHECK(rig.snapshot().power.charge == row.condition);
        CHECK(rig.power.charging_enabled() == (row.condition == power::ChargeCondition::Ok));
    }
    rig.box_temperature_dc.reset();
    rig.rest(power::kStationTempStaleCeilingMs - 5000);
    CHECK(rig.power.charging_enabled());
    rig.rest(8000);
    CHECK_FALSE(rig.power.charging_enabled());
    CHECK(rig.snapshot().power.charge == power::ChargeCondition::Unknown);
    CHECK_FALSE(rig.snapshot().power.box_temperature_dc.has_value());
}

TEST_CASE("skypost power: with the mains out the station relays on its cell" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.power.external_power = false;
    rig.power.soc_percent = 80;
    rig.bring_up();
    glider_seconds(rig, 3);
    CHECK_FALSE(rig.on_air.empty());
    CHECK_FALSE(rig.power.charging_enabled());
    REQUIRE(rig.snapshot().power.hours_left.has_value());
    CHECK(*rig.snapshot().power.hours_left == 17);
}

TEST_CASE("skypost power: a flat cell stops the radio, says so and powers off" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.power.external_power = false;
    rig.bring_up();
    rig.power.battery_mv = power::kFlatMv - 10;
    glider_seconds(rig, 5);
    CHECK(rig.power.powered_off());
    CHECK(rig.rf.sleeps() == 1);
    CHECK(rig.product.status() == RelayStatusReason::OffBatteryFlat);
    rig.on_air.clear();
    glider_seconds(rig, 3);
    CHECK(rig.on_air.empty());
}

TEST_CASE("skypost power: returning mains clears a flat-cell latch after a failed power-off") {
    TBeamRig rig;
    rig.power.external_power = false;
    rig.power.power_off_fails = true;
    rig.bring_up();
    rig.power.battery_mv = power::kFlatMv - 10;
    glider_seconds(rig, 5);
    CHECK(rig.snapshot().power.battery_flat);
    CHECK_FALSE(rig.power.powered_off());

    rig.power.external_power = true;
    rig.power.battery_mv = 4000;
    rig.seconds(5);
    CHECK_FALSE(rig.snapshot().power.battery_flat);
    CHECK(rig.snapshot().power.level == power::PowerLevel::Normal);

    rig.power.external_power = false;
    rig.seconds(5);
    CHECK_FALSE(rig.snapshot().power.battery_flat);
    CHECK(rig.snapshot().power.level == power::PowerLevel::Normal);
}

TEST_CASE("skypost power: a station does not start on a cell under 3.4 V without the mains") {
    TBeamRig on_cell;
    on_cell.power.external_power = false;
    on_cell.power.battery_mv = power::kBootLockoutMv - 1;
    on_cell.bring_up();
    CHECK(on_cell.power.powered_off());
    CHECK(on_cell.on_air.empty());
    TBeamRig on_mains;
    on_mains.power.battery_mv = power::kBootLockoutMv - 1;
    on_mains.bring_up();
    CHECK_FALSE(on_mains.power.powered_off());
}

TEST_CASE("skypost power: a charger that does not answer is reported and the station relays") {
    TBeamRig rig;
    rig.power.answers = false;
    rig.bring_up();
    glider_seconds(rig, 3);
    CHECK_FALSE(rig.snapshot().power.read);
    CHECK_FALSE(rig.on_air.empty());
}

TEST_CASE("skypost update: an update installs once nothing was relayed for 15 minutes" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.bring_up();
    glider_seconds(rig, 3);
    rig.offer(kNewer);
    rig.rest(skypost::UpdateService::kUpdateCheckPeriodMs);
    CHECK(rig.dfu.triggered == 1);
    CHECK(
        std::equal(rig.server.image.begin(), rig.server.image.end(), rig.staging.bytes().begin()));
}

TEST_CASE("skypost update: an offer waits while the station is relaying") {
    TBeamRig rig;
    rig.offer(kNewer);
    rig.bring_up();
    glider_seconds(rig, 5);
    CHECK(rig.snapshot().update.stage == UpdateStage::Waiting);
    rig.rest(kQuarterHourMs - 10000);
    CHECK(rig.dfu.triggered == 0);
    CHECK(rig.staging.writes == 0);
    rig.rest(20000);
    CHECK(rig.dfu.triggered == 1);
    CHECK(rig.rf.sleeps() == 1);
}

TEST_CASE("skypost update: on the cell an update waits for half a charge" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.offer(kNewer);
    rig.power.external_power = false;
    rig.power.soc_percent = 49;
    rig.bring_up();
    rig.rest(kQuarterHourMs + 60000);
    CHECK(rig.snapshot().update.stage == UpdateStage::Waiting);
    CHECK(rig.dfu.triggered == 0);
    rig.power.soc_percent = 50;
    rig.rest(10000);
    CHECK(rig.dfu.triggered == 1);
}

TEST_CASE("skypost update: a unit on the production key refuses an older image" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.dfu.release = true;
    boot_as_main_does(rig);
    rig.offer(kOlder);
    rig.rest(kQuarterHourMs + 60000);
    REQUIRE(std::strcmp(rig.product.settings().wifi_ssid, kStationSsid) == 0);
    CHECK(rig.snapshot().update.stage == UpdateStage::RefusedOlder);
    CHECK(rig.staging.writes == 0);
    CHECK(rig.dfu.triggered == 0);

    rig.offer(kNewer);
    rig.rest(skypost::UpdateService::kUpdateCheckPeriodMs + 60000);
    CHECK(rig.dfu.triggered == 1);

    for (const ports::ImageVersion& offered : {kOlder, kNewer}) {
        TBeamRig development;
        boot_as_main_does(development);
        development.offer(offered);
        development.rest(kQuarterHourMs + 60000);
        CHECK(development.dfu.triggered == 1);
    }
}

TEST_CASE("skypost update: losing Wi-Fi ends a download, which starts over 10 minutes later") {
    TBeamRig rig;
    rig.offer(kNewer);
    rig.bring_up();
    while (rig.snapshot().update.stage != UpdateStage::Downloading && rig.now_ms < kDayMs)
        rig.rest(100);
    REQUIRE(rig.snapshot().update.stage == UpdateStage::Downloading);
    rig.wifi.in_range = false;
    rig.rest(1000);
    CHECK(rig.snapshot().update.stage == UpdateStage::Failed);

    rig.wifi.in_range = true;
    rig.rest(skypost::UpdateService::kUpdateRetryPeriodMs - 10000);
    CHECK(rig.dfu.triggered == 0);
    rig.rest(20000);
    CHECK(rig.dfu.triggered == 1);
    CHECK(
        std::equal(rig.server.image.begin(), rig.server.image.end(), rig.staging.bytes().begin()));
}

TEST_CASE(
    "skypost update: losing install terms mid-download or verify yields staging to local DFU and "
    "restarts cleanly" *
    doctest::test_suite("main")) {
    TBeamRig indoors;
    indoors.offer(kNewer, 60000);
    indoors.bring_up();
    while (indoors.snapshot().update.stage != UpdateStage::Downloading && indoors.now_ms < kDayMs)
        indoors.rest(100);
    REQUIRE(indoors.snapshot().update.stage == UpdateStage::Downloading);
    indoors.pps = false;
    indoors.seconds(2);
    CHECK(indoors.snapshot().update.stage == UpdateStage::Waiting);
    CHECK(indoors.snapshot().update.progress_percent == 0);

    indoors.link.raise_usb_link();
    indoors.run_ms(50);
    const std::string reply = usb_exchange(indoors, [](cbor::Writer& w) {
        w.add_code(link::kCommandKey, link::Command::Dfu);
        w.add_text(link::dfu_key::kVersion, "0.5.0+200");
    });
    CHECK(reader_of(reply).read_boolean(link::acknowledgement_key::kAcknowledge).value());
    CHECK(indoors.dfu.upload_allowed_published);

    TBeamRig traffic;
    traffic.offer(kNewer, 60000);
    traffic.bring_up();
    while (traffic.snapshot().update.stage != UpdateStage::Downloading && traffic.now_ms < kDayMs)
        traffic.rest(100);
    REQUIRE(traffic.snapshot().update.stage == UpdateStage::Downloading);
    traffic.glider_second();
    CHECK(traffic.snapshot().update.stage == UpdateStage::Waiting);
    CHECK(traffic.snapshot().update.progress_percent == 0);

    traffic.rest(kQuarterHourMs + 60000);
    CHECK(traffic.dfu.triggered == 1);
    CHECK(std::equal(traffic.server.image.begin(), traffic.server.image.end(),
                     traffic.staging.bytes().begin()));

    TBeamRig verifying;
    verifying.offer(kNewer, 60000);
    verifying.bring_up();
    while (verifying.snapshot().update.stage != UpdateStage::Verifying && verifying.now_ms < kDayMs)
        verifying.rest(100);
    REQUIRE(verifying.snapshot().update.stage == UpdateStage::Verifying);
    verifying.power.external_power = false;
    verifying.power.soc_percent = 49;
    verifying.rest(power::kBatteryPeriodMs * 2);
    CHECK(verifying.snapshot().update.stage == UpdateStage::Waiting);
    CHECK(verifying.snapshot().update.progress_percent == 0);
}

TEST_CASE("skypost update: an image whose hash differs is never booted" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.offer(kNewer);
    rig.server.offered->image_sha256[0] ^= 1;
    rig.bring_up();
    rig.rest(kQuarterHourMs + 60000);
    CHECK(rig.snapshot().update.stage == UpdateStage::Failed);
    CHECK(rig.dfu.swap_requests == 0);
    CHECK(rig.dfu.triggered == 0);
}

TEST_CASE("skypost update: an image larger than the slot is refused before it is fetched") {
    TBeamRig rig;
    rig.offer(kNewer, 16 * 4096 + 1);
    rig.bring_up();
    rig.rest(kQuarterHourMs + 60000);
    CHECK(rig.snapshot().update.stage == UpdateStage::Failed);
    CHECK(rig.staging.erases == 0);
}

TEST_CASE("skypost update: a rolled-back image or an unhealthy station never triggers an install" *
          doctest::test_suite("main")) {
    TBeamRig unhealthy;
    unhealthy.offer(kNewer);
    unhealthy.link_answers = false;
    unhealthy.bring_up();
    unhealthy.rest(kQuarterHourMs + 60000);
    CHECK(unhealthy.dfu.triggered == 0);
    CHECK(unhealthy.staging.writes == 0);

    TBeamRig reverted;
    reverted.dfu.staged_version_valid = true;
    reverted.dfu.staged_image_version = kNewer;
    reverted.offer(kNewer);
    reverted.bring_up();
    reverted.rest(kQuarterHourMs + 60000);
    CHECK(reverted.dfu.triggered == 0);
    CHECK(reverted.staging.writes == 0);

    const ports::ImageVersion fixed{0, 5, 1, 121};
    reverted.offer(fixed);
    reverted.rest(skypost::UpdateService::kUpdateCheckPeriodMs + kQuarterHourMs);
    CHECK(reverted.dfu.triggered == 1);
}

TEST_CASE(
    "skypost update: ProductCheck accepts a skyPost image class and refuses another product or "
    "unreadable slot" *
    doctest::test_suite("main")) {
    TBeamRig unreadable_slot;
    unreadable_slot.dfu.running_slot.clear();
    unreadable_slot.offer(kNewer);
    unreadable_slot.bring_up();
    unreadable_slot.rest(kQuarterHourMs + 60000);
    CHECK(unreadable_slot.snapshot().update.stage == UpdateStage::Failed);
    CHECK(unreadable_slot.dfu.swap_requests == 0);
    CHECK(unreadable_slot.dfu.triggered == 0);

    TBeamRig wrong_product;
    const std::vector<uint8_t> go_image = mcuboot_image(kGoClass);
    wrong_product.server.offer(kNewer, go_image);
    wrong_product.server.offered->image_sha256 = Sha256::of(go_image.data(), go_image.size());
    wrong_product.bring_up();
    wrong_product.rest(kQuarterHourMs + 60000);
    CHECK(wrong_product.snapshot().update.stage == UpdateStage::Failed);
    CHECK(wrong_product.dfu.swap_requests == 0);
    CHECK(wrong_product.dfu.triggered == 0);

    TBeamRig transient_damage;
    transient_damage.offer(kNewer);
    transient_damage.server.image[0] ^= 1;
    transient_damage.bring_up();
    transient_damage.rest(kQuarterHourMs + 60000);
    CHECK(transient_damage.snapshot().update.stage == UpdateStage::Failed);
    CHECK(transient_damage.dfu.triggered == 0);
    transient_damage.server.image[0] ^= 1;
    transient_damage.rest(skypost::UpdateService::kUpdateCheckPeriodMs + kQuarterHourMs);
    CHECK(transient_damage.dfu.triggered == 1);
}

TEST_CASE(
    "skypost update: UpdateRecord and InstallReport persist before reboot and diagnose a revert" *
    doctest::test_suite("main")) {
    TBeamRig installer;
    installer.offer(kNewer);
    installer.bring_up();
    installer.rest(kQuarterHourMs + 60000);
    REQUIRE(installer.dfu.triggered == 1);
    CHECK(installer.key_value.writes_of("update") == 1);
    CHECK(installer.key_value.writes_of("install.report") == 1);

    TBeamRig reverted;
    reverted.key_value = installer.key_value;
    reverted.dfu.staged_version_valid = true;
    reverted.dfu.staged_image_version = kNewer;
    reverted.clock.set_milliseconds(reverted.now_ms);
    REQUIRE(reverted.product.apply(reverted.settings));
    reverted.product.begin(reverted.now_ms, power::ResetReason::Watchdog);
    CHECK(reverted.product.update().image_state() == dfu::ImageState::Reverted);
    CHECK(reverted.product.update().refused_version() == kNewer);
    REQUIRE(reverted.product.update().install_report().has_value());
    CHECK(reverted.product.update().install_report()->boots == 1);
    CHECK(reverted.product.update().install_report()->reset == power::ResetReason::Watchdog);
}

TEST_CASE("skypost update: a new image confirms on a quiet night, with no aircraft to relay" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.mark_ota_trial();
    rig.offer(kNewer);
    rig.bring_up();
    CHECK(rig.dfu.confirms == 1);
    CHECK(rig.snapshot().update.confirmed);
    CHECK(rig.snapshot().relay.packets_sent == 0);
    CHECK(rig.on_air.empty());
    CHECK(rig.product.may_feed_watchdog());
    uint8_t marker = 0;
    size_t bytes = 0;
    CHECK(rig.key_value.read(skypost::UpdateService::kOtaTrialKey, &marker, sizeof(marker),
                             bytes) == Status::NotFound);
}

TEST_CASE("skypost update: a new image that proves nothing in 10 minutes is rolled back" *
          doctest::test_suite("main")) {
    const struct {
        const char* missing;
        void (*fail)(TBeamRig&);
    } rows[] = {{"Wi-Fi", [](TBeamRig& rig) { rig.wifi.in_range = false; }},
                {"feed", [](TBeamRig& rig) { rig.link_answers = false; }},
                {"PPS", [](TBeamRig& rig) { rig.pps = false; }},
                {"radio", [](TBeamRig& rig) { rig.chip.busy_stuck = true; }}};
    for (const auto& row : rows) {
        CAPTURE(row.missing);
        TBeamRig rig;
        rig.mark_ota_trial();
        rig.offer(kNewer);
        row.fail(rig);
        rig.bring_up();
        rig.rest(skypost::UpdateService::kConfirmCeilingMs - 10000);
        CHECK(rig.product.may_feed_watchdog());
        CHECK(rig.staging.erases == 0);
        rig.rest(10000);
        CHECK(rig.dfu.confirms == 0);
        CHECK_FALSE(rig.product.may_feed_watchdog());
        CHECK(rig.snapshot().update.stage == UpdateStage::RollingBack);
    }
}

TEST_CASE(
    "skypost update: a local install confirms indoors without Wi-Fi, feed or PPS once GNSS speaks" *
    doctest::test_suite("main")) {
    TBeamRig rig;
    rig.dfu.image_confirmed = false;
    rig.wifi.in_range = false;
    rig.link_answers = false;
    rig.pps = false;
    rig.fix = false;
    rig.bring_up();
    CHECK(rig.dfu.confirms == 1);
    CHECK(rig.snapshot().update.confirmed);
    CHECK(rig.snapshot().update.stage == UpdateStage::UpToDate);
    CHECK(rig.product.may_feed_watchdog());
}

TEST_CASE(
    "skypost update: a local install whose GNSS or radio never proves rolls back after 10 minutes" *
    doctest::test_suite("main")) {
    const struct {
        const char* missing;
        void (*fail)(TBeamRig&);
    } rows[] = {{"GNSS", [](TBeamRig& rig) { rig.gnss_present = false; }},
                {"radio", [](TBeamRig& rig) { rig.chip.busy_stuck = true; }}};
    for (const auto& row : rows) {
        CAPTURE(row.missing);
        TBeamRig rig;
        rig.dfu.image_confirmed = false;
        rig.wifi.in_range = false;
        rig.link_answers = false;
        rig.pps = false;
        rig.fix = false;
        row.fail(rig);
        rig.bring_up();
        rig.rest(skypost::UpdateService::kConfirmCeilingMs - 10000);
        CHECK(rig.product.may_feed_watchdog());
        CHECK(rig.snapshot().update.stage == UpdateStage::OnTrial);
        rig.rest(10000);
        CHECK(rig.dfu.confirms == 0);
        CHECK_FALSE(rig.snapshot().update.confirmed);
        CHECK_FALSE(rig.product.may_feed_watchdog());
        CHECK(rig.snapshot().update.stage == UpdateStage::RollingBack);
    }
}

TEST_CASE("skypost update: a Wi-Fi OTA refuses to swap if writing update.ota fails" *
          doctest::test_suite("main")) {
    TBeamRig ota;
    ota.offer(kNewer);
    ota.key_value.refuse_writes = true;
    ota.bring_up();
    ota.rest(kQuarterHourMs + 60000);
    CHECK(ota.dfu.swap_requests == 0);
    CHECK(ota.dfu.triggered == 0);
    CHECK(ota.snapshot().update.stage == UpdateStage::Failed);
}

TEST_CASE(
    "skypost update: Wi-Fi OTA records update.ota and indoor GNSS without PPS records GnssHeard" *
    doctest::test_suite("main")) {
    TBeamRig ota;
    ota.offer(kNewer);
    ota.bring_up();
    ota.rest(kQuarterHourMs + 60000);
    REQUIRE(ota.dfu.triggered == 1);
    uint8_t marker = 0;
    size_t bytes = 0;
    REQUIRE(is_ok(
        ota.key_value.read(skypost::UpdateService::kOtaTrialKey, &marker, sizeof(marker), bytes)));
    CHECK(bytes == 1);
    CHECK(marker == 1);

    TBeamRig indoor_ota;
    indoor_ota.key_value = ota.key_value;
    indoor_ota.dfu.running_image_version = kNewer;
    indoor_ota.dfu.image_confirmed = false;
    indoor_ota.pps = false;
    indoor_ota.fix = false;
    indoor_ota.bring_up();
    CHECK_FALSE(indoor_ota.snapshot().update.confirmed);
    REQUIRE(indoor_ota.product.update().install_report().has_value());
    CHECK(indoor_ota.product.update().install_report()->proof == dfu::Proof::GnssHeard);
}

TEST_CASE("skypost settings: the defaults are valid and a broken field is not") {
    skypost::Settings settings;
    CHECK(valid(settings));
    std::strcpy(settings.wifi_passphrase, "short");
    CHECK_FALSE(valid_wifi(settings));
    settings = {};
    std::memset(settings.wifi_ssid, 'x', sizeof(settings.wifi_ssid));
    CHECK_FALSE(valid_wifi(settings));
    settings = {};
    settings.ogn_port = 0;
    CHECK_FALSE(valid_feeds(settings));
    settings = {};
    std::strcpy(settings.adsbfi_host, "a b");
    CHECK_FALSE(valid_feeds(settings));
    settings = {};
    settings.antenna_gain_centi_dbd = 1501;
    CHECK_FALSE(valid_antenna(settings));
    settings = {};
    settings.cable_loss_centi_db = -1;
    CHECK_FALSE(valid_antenna(settings));

    TBeamRig rig;
    rig.settings.ogn_host[0] = '\0';
    rig.boot();
    CHECK_FALSE(rig.applied);
}

TEST_CASE("skypost settings: refused Wi-Fi settings keep failing and leave the station untouched") {
    TBeamRig rig;
    rig.bring_up();
    skypost::Settings broken = rig.settings;
    broken.wifi_ssid[0] = '\0';
    broken.wifi_passphrase[0] = '\0';
    broken.relay_mode = uplink::RelayMode::Wide;
    CHECK_FALSE(rig.product.apply(broken));
    CHECK_FALSE(rig.product.apply(broken));
    CHECK(std::strcmp(rig.snapshot().feed.wifi.ssid, kStationSsid) == 0);
    CHECK(rig.snapshot().relay.mode == uplink::RelayMode::Normal);
}

TEST_CASE("skypost settings: a station is named post-00xxxx after its serial") {
    char slug[skypost::kStationSlugBytes];
    CHECK(skypost::station_slug(uint16_t{0x5AFE}, slug, sizeof(slug)) == 11);
    CHECK(std::strcmp(slug, "post-005afe") == 0);
    CHECK(skypost::station_slug(std::nullopt, slug, sizeof(slug)) == 0);
    CHECK(slug[0] == '\0');
    CHECK(skypost::station_slug(uint16_t{0}, slug, sizeof(slug)) == 0);
    CHECK(slug[0] == '\0');
    CHECK(skypost::station_slug(uint16_t{0x5AFE}, slug, sizeof(slug) - 1) == 0);
    CHECK(slug[0] == '\0');
}

TEST_CASE("skypost minute count: a count leaves 60 s after it came") {
    skypost::MinuteCount count;
    count.add(500, 3);
    count.add(30000);
    CHECK(count.per_min(59999) == 4);
    CHECK(count.per_min(60000) == 1);
    CHECK(count.per_min(500000) == 0);
}

TEST_CASE("skypost gnss: one late, early or unfixed solution does not move the station's second") {
    skypost::GnssService gnss;
    const auto edge = [&gnss](uint32_t edge_s, uint32_t utc_offset_s, bool fix_valid = true) {
        gnss.take_pps({true, uint64_t{edge_s} * 1000000}, uint64_t{edge_s} * 1000000 + 100000);
        gnss::GnssSolution solution =
            timed_fix({.utc_offset_s = utc_offset_s, .sentences = edge_s});
        solution.fix_valid = fix_valid;
        gnss.apply(solution, edge_s * 1000 + 100);
    };
    edge(9, 0, false);
    CHECK_FALSE(gnss.state().pps_locked);
    edge(10, 0);
    edge(11, 0);
    CHECK(gnss.utc_at(11000000)->utc_s == kBaseUtcS + 1);
    edge(12, 2);
    CHECK(gnss.utc_at(12500000)->utc_s == kBaseUtcS + 2);
    CHECK(gnss.utc_at(12500000)->into_ms == 500);
    edge(13, 4);
    CHECK(gnss.utc_at(13000000)->utc_s == kBaseUtcS + 3);
    edge(14, 4);
    CHECK(gnss.utc_at(14000000)->utc_s == kBaseUtcS + 4);
    edge(15, 9, false);
    CHECK(gnss.utc_at(15000000)->utc_s == kBaseUtcS + 5);
    edge(16, 10);
    CHECK(gnss.utc_at(16000000)->utc_s == kBaseUtcS + 6);
    edge(17, 11);
    CHECK(gnss.utc_at(17000000)->utc_s == kBaseUtcS + 11);
}

TEST_CASE("skypost baro: QNH comes from the barometer and a 3D GNSS MSL altitude" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.altitude_msl_mm = 49000;
    rig.pressure_mpa = 102820000;
    rig.box_temperature_dc = 215;
    rig.bring_up();

    REQUIRE(rig.snapshot().baro.fresh);
    REQUIRE(rig.snapshot().baro.qnh_mpa.has_value());
    CHECK(std::abs(static_cast<int32_t>(*rig.snapshot().baro.qnh_mpa) - 103420000) < 15000);
    REQUIRE(rig.snapshot().gnss.altitude_msl_mm.has_value());
    CHECK(*rig.snapshot().gnss.altitude_msl_mm == 49000);
    CHECK(rig.snapshot().gnss.vdop_e2 == 150);

    rig.press();
    CHECK(rig.product.screen().page() == skypost::pages::Page::Qnh);
}

TEST_CASE("skypost baro: a 2D fix never seeds QNH and a stale barometer clears it") {
    TBeamRig rig;
    rig.fix_mode = 2;
    rig.altitude_msl_mm = 49000;
    rig.pressure_mpa = 102820000;
    rig.bring_up();

    CHECK(rig.snapshot().baro.fresh);
    CHECK_FALSE(rig.snapshot().gnss.altitude_msl_mm.has_value());
    CHECK_FALSE(rig.snapshot().baro.qnh_mpa.has_value());

    rig.fix_mode = 3;
    rig.seconds(2);
    REQUIRE(rig.snapshot().baro.qnh_mpa.has_value());

    rig.fix = false;
    rig.seconds(6);
    CHECK_FALSE(rig.snapshot().gnss.fix_valid);
    CHECK(rig.snapshot().baro.qnh_mpa.has_value());

    rig.box_temperature_dc.reset();
    rig.rest(skypost::BaroService::kBarometerStaleCeilingMs + 1000);
    CHECK(rig.snapshot().baro.seen);
    CHECK_FALSE(rig.snapshot().baro.fresh);
    CHECK_FALSE(rig.snapshot().baro.qnh_mpa.has_value());
}

TEST_CASE("skypost baro: fetches the closest METAR by GPS position and expires stale observations" *
          doctest::test_suite("main")) {
    TBeamRig rig;
    rig.altitude_msl_mm = 49000;
    rig.pressure_mpa = 102820000;
    ports::MetarReport report{};
    std::strcpy(report.icao, "LFBD");
    report.distance_km = 2;
    report.observed_utc_s = kBaseUtcS;
    report.qnh_hpa = 1034;
    rig.server.metar = report;
    rig.bring_up();

    CHECK(rig.server.metar_fetches == 1);
    CHECK(rig.server.last_metar_latitude_1e7 == kFixLatitude1e7);
    CHECK(rig.server.last_metar_longitude_1e7 == kFixLongitude1e7);
    CHECK(rig.snapshot().baro.metar.fresh);
    CHECK(std::strcmp(rig.snapshot().baro.metar.icao, "LFBD") == 0);
    CHECK(rig.snapshot().baro.metar.qnh_hpa == 1034);

    rig.server.metar->observed_utc_s =
        kBaseUtcS - skypost::BaroService::kMetarObservationStaleCeilingS - 60;
    rig.rest(skypost::BaroService::kMetarRefreshPeriodMs + 1000);
    CHECK(rig.server.metar_fetches >= 2);
    CHECK_FALSE(rig.snapshot().baro.metar.fresh);
}

TEST_CASE(
    "skypost uplink: a short deferral on a busy channel finishes its airtime without a miss") {
    TBeamRig rig;
    rig.random.fails = true;
    rig.bring_up();
    for (int i = 0; i < 10; i++) rig.ogn.deliver(numbered_glider(rig, i));

    rig.chip.rssi_dbm = -50;
    while (rig.snapshot().relay.deferrals == 0) rig.run_ms(1);
    REQUIRE(rig.snapshot().relay.missed == 0);

    rig.chip.rssi_dbm = -110;
    uint32_t tx_done_at_ms = 0;
    for (int step = 0; step < 80; step++) {
        rig.clock.set_milliseconds(rig.now_ms);
        if (rig.phase_ms() == static_cast<int>(TBeamRig::kFixLatencyMs)) rig.push_second();
        rig.answer(rig.ogn, rig.ogn_accepted);
        rig.answer(rig.adsbfi, rig.adsbfi_accepted);
        rig.product.run_pass(rig.now_ms, {rig.pps, uint64_t{rig.now_ms / 1000} * 1000000});
        rig.rf.use_antenna(rig.product.settings().antenna_gain_centi_dbd,
                           rig.product.settings().cable_loss_centi_db);
        if (tx_done_at_ms != 0 && rig.now_ms >= tx_done_at_ms) {
            rig.chip.signal_tx_done();
            tx_done_at_ms = 0;
        }
        rig.rf.service(rig.now_ms);
        uint8_t sent[255];
        uint8_t bytes = 0;
        if (rig.chip.take_tx(sent, bytes)) {
            rig.on_air.push_back({rig.phase_ms(), rig.utc_s(), {sent, sent + bytes}});
            tx_done_at_ms = rig.now_ms + 9;
        }
        rig.now_ms += 1;
    }

    CHECK(rig.on_air.size() == 1);
    CHECK(rig.snapshot().relay.packets_sent == 1);
    CHECK(rig.snapshot().relay.missed == 0);
}
