#include <cstdint>
#include <string>

#include "core/comms/peer.h"
#include "core/power/cable.h"
#include "core/power/shutdown.h"
#include "doctest/doctest.h"
#include "test/support/bravo_served.h"
#include "test/support/paired_products.h"
#include "test/support/timed_fix.h"
#include "test/support/update_rig.h"

using namespace skyblip;

namespace {

constexpr int32_t kFlyingSpeedMmS = 25000;
constexpr int32_t kParkedSpeedMmS = 0;

void hold_go_button(PairedProducts& pair, bool with_pad = false) {
    pair.go.platform.board_gpio().button_down = true;
    if (with_pad) pair.go.platform.board_gpio().pad_down = true;
    pair.run_for(power::kLongPressHoldMs + 100);
    pair.go.platform.board_gpio().button_down = false;
    if (with_pad) pair.go.platform.board_gpio().pad_down = false;
}

void hold_bravo_button(PairedProducts& pair) {
    pair.bravo.platform.set_button_down(true);
    pair.run_for(power::kLongPressHoldMs + 100);
    pair.bravo.platform.set_button_down(false);
}

void settle_both(PairedProducts& pair) { pair.run_for(power::kParkSettleMs + 1000); }

void enable_cable_mode(PairedProducts& pair, bool go_cable, bool bravo_cable) {
    if (go_cable) {
        pair.go.settings().power_switch = power::Switch::Cable;
        pair.go.platform.battery().external_power = true;
    }
    if (bravo_cable) {
        pair.bravo.product.settings().power_switch = power::Switch::Cable;
        pair.bravo.platform.battery().external_power = true;
    }
    pair.run_for(5000);
}

void push_go_speed(PairedProducts& pair, int32_t speed_mm_s, int seconds) {
    for (int i = 0; i < seconds; i++) {
        pair.go.product.bus().gnss.push(timed_fix({.utc_offset_s = pair.go.utc_offset_s++,
                                                   .sentences = ++pair.go.fix_updates,
                                                   .speed_mm_s = speed_mm_s}));
        pair.run_for(1000);
    }
}

void push_bravo_speed(PairedProducts& pair, int32_t speed_mm_s, int seconds) {
    for (int i = 0; i < seconds; i++) {
        pair.bravo.push_fix(speed_mm_s);
        pair.bravo.utc_offset_s++;
        pair.run_for(1000);
    }
}

void open_bravo_upload_window(PairedProducts& pair) {
    const uint16_t phone_session = 2;
    pair.bravo.platform.link().raise_link(phone_session);
    const std::string request =
        complete_registry_frame("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    events::RxFrame frame{};
    frame.session_id = phone_session;
    frame.endpoint = events::Endpoint::Config;
    frame.bytes = static_cast<uint16_t>(request.size());
    std::memcpy(frame.data.data(), request.data(), request.size());
    REQUIRE(pair.bravo.platform.link().push_rx(frame));
    pair.run_for(200);
    pair.bravo.product.config_link().config().confirm();
    pair.run_for(200);
}

}

TEST_CASE("bravo power: a long press on the Go switches off its paired Bravo" *
          doctest::test_suite("main")) {
    PairedProducts pair;
    pair.pair_and_store();
    REQUIRE(pair.go_pinned());
    REQUIRE(pair.peer().paired());

    hold_go_button(pair);
    REQUIRE(pair.go.product.shutdown().reason() == power::ShutdownReason::LongPress);
    pair.run_for(200);
    REQUIRE(pair.bravo.product.shutdown().going_down());
    CHECK(pair.bravo.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);

    settle_both(pair);
    CHECK(pair.go.product.ready_to_power_off());
    CHECK(pair.bravo.product.ready_to_power_off());
}

TEST_CASE("bravo power: a long press on Bravo switches off its paired Go" *
          doctest::test_suite("main")) {
    PairedProducts pair;
    pair.pair_and_store();
    REQUIRE(pair.go_pinned());
    REQUIRE(pair.peer().paired());

    hold_bravo_button(pair);
    REQUIRE(pair.bravo.product.shutdown().reason() == power::ShutdownReason::LongPress);
    pair.run_for(200);
    REQUIRE(pair.go.product.shutdown().going_down());
    CHECK(pair.go.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);

    settle_both(pair);
    CHECK(pair.bravo.product.ready_to_power_off());
    CHECK(pair.go.product.ready_to_power_off());
}

TEST_CASE("bravo power: stowing the Go switches off its paired Bravo") {
    PairedProducts pair;
    pair.pair_and_store();

    hold_go_button(pair, true);
    REQUIRE(pair.go.product.shutdown().reason() == power::ShutdownReason::Stow);
    pair.run_for(200);
    CHECK(pair.bravo.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);

    settle_both(pair);
    CHECK(pair.go.product.ready_to_power_off());
    CHECK(pair.bravo.product.ready_to_power_off());
}

TEST_CASE("bravo power: a link power-off switches off only the unit it was sent to") {
    SUBCASE("on the Go") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.go.product.shutdown().request(power::ShutdownReason::LinkRequest, pair.now_ms);
        settle_both(pair);
        CHECK(pair.go.product.ready_to_power_off());
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
    SUBCASE("on Bravo") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.bravo.product.shutdown().request(power::ShutdownReason::LinkRequest, pair.now_ms);
        settle_both(pair);
        CHECK(pair.bravo.product.ready_to_power_off());
        CHECK_FALSE(pair.go.product.shutdown().going_down());
    }
}

TEST_CASE("bravo power: low battery, install and cable-gone never switch off the paired peer") {
    SUBCASE("low battery on Bravo") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.bravo.product.shutdown().request(power::ShutdownReason::LowBattery, pair.now_ms);
        settle_both(pair);
        CHECK(pair.bravo.product.ready_to_power_off());
        CHECK_FALSE(pair.go.product.shutdown().going_down());
    }
    SUBCASE("low battery on the Go") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.go.product.shutdown().request(power::ShutdownReason::LowBattery, pair.now_ms);
        settle_both(pair);
        CHECK(pair.go.product.ready_to_power_off());
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
    SUBCASE("install on the Go") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.go.product.shutdown().request(power::ShutdownReason::Install, pair.now_ms);
        pair.run_for(2000);
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
    SUBCASE("cable-gone on the Go") {
        PairedProducts pair;
        pair.pair_and_store();
        enable_cable_mode(pair, true, false);
        pair.go.platform.battery().external_power = false;
        pair.run_for(power::kCableGoneHoldMs + 10000);
        REQUIRE(pair.go.product.shutdown().reason() == power::ShutdownReason::CableGone);
        settle_both(pair);
        CHECK(pair.go.product.ready_to_power_off());
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
    SUBCASE("cable-gone on Bravo while the Go stays on its own cable") {
        PairedProducts pair;
        pair.pair_and_store();
        enable_cable_mode(pair, true, true);
        pair.bravo.platform.battery().external_power = false;
        pair.run_for(power::kCableGoneHoldMs + 10000);
        REQUIRE(pair.bravo.product.shutdown().reason() == power::ShutdownReason::CableGone);
        settle_both(pair);
        CHECK(pair.bravo.product.ready_to_power_off());
        CHECK_FALSE(pair.go.product.shutdown().going_down());
    }
}

TEST_CASE("bravo power: in flight a long press switches off only that unit, and landing stays on") {
    SUBCASE(
        "airborne Go refuses Bravo's long press even when Bravo has no fix, and stays on after "
        "landing") {
        PairedProducts pair;
        pair.pair_and_store();
        push_go_speed(pair, kFlyingSpeedMmS, 3);
        REQUIRE(pair.go.state().flight.confirmed_state == flight::FlightState::Airborne);
        REQUIRE(pair.bravo.state().flight.confirmed_state == flight::FlightState::Unknown);

        hold_bravo_button(pair);
        settle_both(pair);
        CHECK(pair.bravo.product.ready_to_power_off());
        CHECK_FALSE(pair.go.product.shutdown().going_down());

        push_go_speed(pair, kParkedSpeedMmS, 3);
        REQUIRE(pair.go.state().flight.confirmed_state == flight::FlightState::Ground);
        CHECK_FALSE(pair.go.product.shutdown().going_down());
    }
    SUBCASE("airborne Go does not ask Bravo to power off") {
        PairedProducts pair;
        pair.pair_and_store();
        push_go_speed(pair, kFlyingSpeedMmS, 3);
        REQUIRE(pair.go.state().flight.confirmed_state == flight::FlightState::Airborne);
        REQUIRE(pair.bravo.state().flight.confirmed_state == flight::FlightState::Unknown);

        hold_go_button(pair);
        settle_both(pair);
        CHECK(pair.go.product.ready_to_power_off());
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
    SUBCASE("airborne Bravo refuses the Go's long press") {
        PairedProducts pair;
        pair.pair_and_store();
        push_bravo_speed(pair, kFlyingSpeedMmS, 3);
        REQUIRE(pair.bravo.state().flight.confirmed_state == flight::FlightState::Airborne);
        REQUIRE(pair.go.state().flight.confirmed_state == flight::FlightState::Unknown);

        hold_go_button(pair);
        settle_both(pair);
        CHECK(pair.go.product.ready_to_power_off());
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
}

TEST_CASE("bravo power: a unit receiving firmware ignores peer switch-off") {
    SUBCASE("Bravo updating ignores the Go's long press") {
        PairedProducts pair;
        pair.pair_and_store();
        open_bravo_upload_window(pair);
        REQUIRE(pair.bravo.product.config_link().config().updating());

        hold_go_button(pair);
        settle_both(pair);
        CHECK(pair.go.product.ready_to_power_off());
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());
    }
    SUBCASE("the Go updating ignores Bravo's long press") {
        PairedProducts pair;
        pair.pair_and_store();
        open_upload_window(pair.go);
        REQUIRE(pair.go.product.config_link().config().updating());

        hold_bravo_button(pair);
        settle_both(pair);
        CHECK(pair.bravo.product.ready_to_power_off());
        CHECK_FALSE(pair.go.product.shutdown().going_down());
    }
}

TEST_CASE("bravo power: in cable mode, a paired switch-off on the cable keeps the peer off") {
    SUBCASE("Bravo switches off a Go in cable mode on the cable") {
        PairedProducts pair;
        pair.pair_and_store();
        enable_cable_mode(pair, true, false);

        hold_bravo_button(pair);
        settle_both(pair);
        REQUIRE(pair.bravo.product.ready_to_power_off());
        REQUIRE(pair.go.product.ready_to_power_off());
        CHECK(pair.go.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);
        CHECK_FALSE(pair.go.product.cable_returned());
    }
    SUBCASE("the Go switches off a Bravo in cable mode on the cable, leaving it charging") {
        PairedProducts pair;
        pair.pair_and_store();
        enable_cable_mode(pair, false, true);

        hold_go_button(pair);
        settle_both(pair);
        REQUIRE(pair.go.product.ready_to_power_off());
        REQUIRE(pair.bravo.product.ready_to_power_off());
        CHECK(pair.bravo.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);
        CHECK_FALSE(pair.bravo.product.cable_returned());
        CHECK(pair.bravo.product.charges_on_cable());
    }
}

TEST_CASE("bravo power: a blocked BLE write during parking retries until the peer hears it") {
    SUBCASE("Go to Bravo") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.go.platform.central().writes_to_block = 100;

        hold_go_button(pair);
        REQUIRE(pair.go.product.shutdown().phase() == power::ShutdownPhase::Parking);
        pair.run_for(500);
        REQUIRE(pair.go.product.shutdown().phase() == power::ShutdownPhase::Parking);
        CHECK_FALSE(pair.bravo.product.shutdown().going_down());

        pair.go.platform.central().writes_to_block = 0;
        pair.run_for(500);
        CHECK(pair.bravo.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);
    }
    SUBCASE("Bravo to Go") {
        PairedProducts pair;
        pair.pair_and_store();
        pair.bravo.platform.link().force_status(Status::WouldBlock, false);

        hold_bravo_button(pair);
        REQUIRE(pair.bravo.product.shutdown().phase() == power::ShutdownPhase::Parking);
        pair.run_for(500);
        REQUIRE(pair.bravo.product.shutdown().phase() == power::ShutdownPhase::Parking);
        CHECK_FALSE(pair.go.product.shutdown().going_down());

        pair.bravo.platform.link().force_status(Status::Ok);
        pair.run_for(500);
        CHECK(pair.go.product.shutdown().reason() == power::ShutdownReason::PeerPowerOff);
    }
}

TEST_CASE("bravo power: an unpaired stranger cannot switch off Bravo") {
    Served served(false);
    served.run_for(1000);
    comms::PeerClaim claim{};
    claim.boot_epoch = 1;
    claim.paired = true;
    claim.power_off = true;
    uint8_t frame[comms::kPeerClaimWidestBytes];
    const int bytes = comms::write_peer_claim(claim, frame, sizeof(frame));
    REQUIRE(bytes > 0);
    REQUIRE(served.go.write(std::string(reinterpret_cast<const char*>(frame),
                                        static_cast<size_t>(bytes))) == Status::Ok);
    served.run_for(500);
    CHECK_FALSE(served.rig.product.shutdown().going_down());
}
