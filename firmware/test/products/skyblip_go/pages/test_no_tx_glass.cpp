#include <cstdint>

#include "core/timing/slot.h"
#include "core/timing/transmit_gate.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/nearby.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pages/self_test.h"
#include "products/skyblip_go/self_test_parts.h"
#include "simulator/simulator.h"
#include "test/support/glass_text.h"
#include "test/support/simulator_run.h"

using namespace skyblip;

namespace {

bool wears_no_tx(simulator::Simulator& simulator, const char* reason) {
    if (simulator.product().screen().page() == go::Page::Radar)
        return reads_at(simulator.panel(), go::kNoTxPad, 2, "NO", 2, false) &&
               reads_at(simulator.panel(), 34, 2, "TX", 2, false) &&
               reads_at(simulator.panel(), go::kNoTxPad, go::kRadarNoTxHeight + 1, reason, 1,
                        false);
    return reads_at(simulator.panel(), go::kNoTxMargin, go::kNoTxTallTextY, go::kNoTxWord, 1,
                    false) &&
           reads_at(simulator.panel(), go::kNoTxMargin, go::kNoTxReasonY, reason, 1, false);
}

uint32_t tap(simulator::Simulator& simulator, uint32_t now_ms) {
    simulator.world().tap_pad();
    run_on(simulator, now_ms, 800);
    return now_ms + 805;
}

uint32_t press(simulator::Simulator& simulator, uint32_t now_ms) {
    simulator.world().press_button();
    run_on(simulator, now_ms, 800);
    return now_ms + 805;
}

uint32_t open_from_nearby(simulator::Simulator& simulator, uint32_t now_ms, go::MenuRow page) {
    now_ms = tap(simulator, now_ms);
    now_ms = press(simulator, now_ms);
    for (int row = 0; row < 8 && simulator.product().screen().menu_focus() != page; row++)
        now_ms = tap(simulator, now_ms);
    now_ms = press(simulator, now_ms);
    run_on(simulator, now_ms, 2000);
    return now_ms + 2005;
}

int row_of(ports::Capability capability) {
    for (int i = 0; i < go::kSelfTestPartCount; i++)
        if (go::kSelfTestParts[i].capability == capability) return i;
    return -1;
}

void hold_every_position(simulator::Simulator& simulator) {
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(120);
    simulator.world().gnss().latency_ms = 600;
}

bool row_reads(simulator::Simulator& simulator, ports::Capability capability, const char* text) {
    const int y = go::self_test_row_y(row_of(capability));
    return reads_in(simulator.panel(), text, 0, y, go::kGlassWidth, y + go::kSelfTestRowHeight);
}

}

TEST_CASE("no tx glass: a PPS lost puts NO TX PPS on the radar, then takes it off") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    const uint32_t settled_ms = past_settling(simulator);
    run_on(simulator, settled_ms, 3000);
    CHECK_FALSE(wears_no_tx(simulator, "PPS"));

    simulator.world().set_pps_locked(false);
    const uint32_t lost_ms = settled_ms + 3005;
    const uint32_t hold_ms = timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs;
    run_on(simulator, lost_ms, hold_ms - 1500);
    CHECK_FALSE(simulator.product().state().transmit.transmits());
    CHECK_FALSE(wears_no_tx(simulator, "PPS"));
    run_on(simulator, lost_ms + hold_ms - 1495, 4500);
    REQUIRE(simulator.product().screen().page() == go::Page::Radar);
    CHECK(wears_no_tx(simulator, "PPS"));

    simulator.world().set_pps_locked(true);
    const uint32_t back_ms = lost_ms + hold_ms + 3005;
    run_on(simulator, back_ms, timing::TransmitGate::kNoTxHoldMs - 2000);
    CHECK(simulator.product().state().transmit.transmits());
    CHECK(wears_no_tx(simulator, "PPS"));
    run_on(simulator, back_ms + timing::TransmitGate::kNoTxHoldMs - 1995, 3000);
    CHECK_FALSE(wears_no_tx(simulator, "PPS"));
}

TEST_CASE("no tx glass: a single missing edge stops the bursts for a second, and no mark shows") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(120);
    const uint32_t settled_ms = past_settling(simulator);
    run_on(simulator, settled_ms, 20000);
    const uint32_t shakes = simulator.platform().annunciator().motor_starts();

    const uint32_t lost_ms = settled_ms + 20005;
    simulator.world().set_pps_locked(false);
    run_on(simulator, lost_ms, timing::kPpsEdgeMaxAgeMs + 300);
    CHECK_FALSE(simulator.product().state().transmit.transmits());
    simulator.world().set_pps_locked(true);
    run_on(simulator, lost_ms + timing::kPpsEdgeMaxAgeMs + 305, 15000);
    CHECK(simulator.product().state().transmit.transmits());
    CHECK(simulator.product().state().transmit.shown() == timing::NoTx::None);
    CHECK_FALSE(wears_no_tx(simulator, "PPS"));
    CHECK(simulator.platform().annunciator().motor_starts() == shakes);
}

TEST_CASE("no tx glass: the self test says how the radio and the receiver work now") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    const uint32_t settled_ms = past_settling(simulator);
    uint32_t now_ms = open_from_nearby(simulator, settled_ms, go::MenuRow::SelfTest);
    REQUIRE(simulator.product().screen().page() == go::Page::SelfTest);
    CHECK(row_reads(simulator, ports::Capability::Rf, "SX1262 CCA OK"));
    CHECK(row_reads(simulator, ports::Capability::Gnss, "L76K 2 HZ"));
    CHECK(row_reads(simulator, ports::Capability::Gnss, "PASS"));

    simulator.world().set_pps_locked(false);
    run_on(simulator, now_ms, timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs + 2000);
    REQUIRE(simulator.product().screen().page() == go::Page::SelfTest);
    CHECK(row_reads(simulator, ports::Capability::Gnss, "L76K NO PPS"));
    CHECK(row_reads(simulator, ports::Capability::Gnss, go::kSelfTestNoTxVerdict));
    CHECK(row_reads(simulator, ports::Capability::Rf, "PASS"));
    CHECK(wears_no_tx(simulator, "PPS"));
}

TEST_CASE("no tx glass: in flight the Go shakes once as NO TX appears, not again while it stays") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(120);
    const uint32_t settled_ms = past_settling(simulator);
    run_on(simulator, settled_ms, 20000);
    REQUIRE(simulator.product().state().flight.confirmed_state == flight::FlightState::Airborne);

    simulator.world().set_pps_locked(false);
    const uint32_t lost_ms = settled_ms + 20005;
    const uint32_t shown_ms =
        lost_ms + timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs;
    run_on(simulator, lost_ms, shown_ms - lost_ms - 2000);
    const uint32_t before = simulator.platform().annunciator().motor_starts();
    const uint32_t cuts = simulator.platform().annunciator().guard_cuts();
    run_on(simulator, shown_ms - 1995, 4000);
    REQUIRE(wears_no_tx(simulator, "PPS"));
    CHECK(simulator.platform().annunciator().motor_starts() == before + 1);
    run_on(simulator, shown_ms + 2010, 30000);
    CHECK(simulator.platform().annunciator().motor_starts() == before + 1);
    CHECK_FALSE(simulator.platform().annunciator().vibrating());
    CHECK(simulator.platform().annunciator().guard_cuts() == cuts);
}

TEST_CASE("no tx glass: in flight NO TX shakes once while an announced target stands silent") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(120);
    const uint32_t settled_ms = past_settling(simulator);
    run_on(simulator, settled_ms, 20000);
    REQUIRE(simulator.product().state().flight.confirmed_state == flight::FlightState::Airborne);

    simulator.world().add_threat();
    const uint32_t threat_ms = settled_ms + 20005;
    run_on(simulator, threat_ms, 5000);
    REQUIRE(simulator.announcing_level() == traffic::Level::Advisory);

    simulator.world().set_pps_locked(false);
    const uint32_t lost_ms = threat_ms + 5005;
    const uint32_t shown_ms =
        lost_ms + timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs;
    run_on(simulator, lost_ms, shown_ms - lost_ms - 2000);
    const uint32_t before = simulator.platform().annunciator().motor_starts();
    run_on(simulator, shown_ms - 1995, 4000);
    REQUIRE(wears_no_tx(simulator, "PPS"));
    REQUIRE(simulator.announcing_level() == traffic::Level::Advisory);
    CHECK(simulator.platform().annunciator().motor_starts() == before + 1);
}

TEST_CASE("no tx glass: on the ground NO TX appears without a shake, which comes at takeoff") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(0);
    const uint32_t settled_ms = past_settling(simulator);
    REQUIRE(simulator.product().state().flight.confirmed_state != flight::FlightState::Airborne);
    const uint32_t before = simulator.platform().annunciator().motor_starts();
    simulator.world().set_pps_locked(false);
    run_on(simulator, settled_ms,
           timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs + 3000);
    REQUIRE(wears_no_tx(simulator, "PPS"));
    CHECK(simulator.platform().annunciator().motor_starts() == before);

    simulator.world().set_speed_kt(120);
    run_on(simulator,
           settled_ms + timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs + 3005, 30000);
    REQUIRE(simulator.product().state().flight.confirmed_state == flight::FlightState::Airborne);
    CHECK(simulator.platform().annunciator().motor_starts() == before + 1);
}

TEST_CASE("no tx glass: a radio that stops answering reads NO CCA and NO TX on the self test") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    const uint32_t settled_ms = past_settling(simulator);
    const uint32_t now_ms = open_from_nearby(simulator, settled_ms, go::MenuRow::SelfTest);
    REQUIRE(simulator.product().screen().page() == go::Page::SelfTest);
    simulator.platform().chips().radio.busy_stuck = true;
    run_on(simulator, now_ms,
           go::RadioService::kRadioAnswerMaxAgeMs + timing::TransmitGate::kNoTxHoldMs + 2000);
    CHECK(row_reads(simulator, ports::Capability::Rf, "SX1262 NO CCA"));
    CHECK(row_reads(simulator, ports::Capability::Rf, go::kSelfTestNoTxVerdict));
    CHECK(row_reads(simulator, ports::Capability::Gnss, "PASS"));
    CHECK(wears_no_tx(simulator, "RADIO"));
}

TEST_CASE("no tx glass: the status page names what the Go waits on beside TX OFF") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    const uint32_t settled_ms = past_settling(simulator);
    const uint32_t now_ms = open_from_nearby(simulator, settled_ms, go::MenuRow::Status);
    REQUIRE(simulator.product().screen().page() == go::Page::Status);
    CHECK(reads_in(simulator.panel(), "TX ON", 100, 0, go::kGlassWidth, go::kGlassHeight));
    simulator.world().set_pps_locked(false);
    run_on(simulator, now_ms, timing::kPpsEdgeMaxAgeMs + 2000);
    CHECK(reads_in(simulator.panel(), "TX OFF PPS", 100, 0, go::kGlassWidth, go::kGlassHeight));
}

TEST_CASE("no tx glass: nearby's Go row reads its figures, and keeps them once the gate closes") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    uint32_t now_ms = past_settling(simulator);
    now_ms = tap(simulator, now_ms);
    REQUIRE(simulator.product().screen().page() == go::Page::Nearby);
    run_on(simulator, now_ms, 2000);
    const int row_bottom = go::kNearbyUnitY + go::kNearbyLineHeight;
    CHECK_FALSE(reads_in(simulator.panel(), "TX OFF", 0, go::kNearbyUnitY, go::kGlassWidth,
                         row_bottom, go::kNearbyScale));

    simulator.world().set_pps_locked(false);
    run_on(simulator, now_ms + 2005, timing::kPpsEdgeMaxAgeMs + 2000);
    REQUIRE_FALSE(simulator.product().state().transmit.transmits());
    CHECK_FALSE(reads_in(simulator.panel(), "TX OFF", 0, go::kNearbyUnitY, go::kGlassWidth,
                         row_bottom, go::kNearbyScale));
    CHECK(reads_in(simulator.panel(), "TFC", 0, go::kNearbyUnitY, go::kGlassWidth, row_bottom));
}

TEST_CASE(
    "no tx glass: positions held past 5 s put NO TX HELD on the radar, and Status still goes") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    hold_every_position(simulator);
    const uint32_t settled_ms = past_settling(simulator);
    run_on(simulator, settled_ms, 25000);
    const timing::TransmitGate& gate = simulator.product().state().transmit;
    CHECK(gate.transmits());
    CHECK(gate.unmet() == timing::NoTx::Held);
    REQUIRE(simulator.product().screen().page() == go::Page::Radar);
    CHECK(wears_no_tx(simulator, "HELD"));
    CHECK(count_payloads(simulator.world().air(), adsl::Packet::kPayloadTypePosition) == 0);
    CHECK(count_payloads(simulator.world().air(), adsl::Packet::kPayloadTypeStatus) > 0);
}

TEST_CASE("no tx glass: held positions read TX OFF HELD on status") {
    simulator::Simulator status;
    REQUIRE(status.setup() == Status::Ok);
    hold_every_position(status);
    uint32_t now_ms = past_settling(status);
    run_on(status, now_ms, 10000);
    open_from_nearby(status, now_ms + 10005, go::MenuRow::Status);
    REQUIRE(status.product().screen().page() == go::Page::Status);
    CHECK(reads_in(status.panel(), "TX OFF HELD", 100, 0, go::kGlassWidth, go::kGlassHeight));
}

TEST_CASE("no tx glass: a fix lost in flight shows NO TX FIX or SIGNAL on G meter, not on radar") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    uint32_t now_ms = past_settling(simulator);
    while (simulator.product().screen().page() != go::Page::GMeter) now_ms = tap(simulator, now_ms);
    REQUIRE(simulator.product().screen().page() == go::Page::GMeter);

    simulator.world().set_fix(false);
    const uint32_t lost_ms = timing::TransmitGate::kNoTxHoldMs + 6000;
    run_on(simulator, now_ms, lost_ms);
    CHECK(wears_no_tx(simulator, "FIX"));
    CHECK(reads_in(simulator.panel(), "G METER", 30, 0, 170, 21, 2));

    simulator.world().gnss().time_lost = true;
    run_on(simulator, now_ms + lost_ms + 5, 3000);
    CHECK(wears_no_tx(simulator, "SIGNAL"));

    now_ms = now_ms + lost_ms + 3010;
    while (simulator.product().screen().page() != go::Page::Radar) now_ms = tap(simulator, now_ms);
    REQUIRE(simulator.product().screen().page() == go::Page::Radar);
    CHECK_FALSE(wears_no_tx(simulator, "SIGNAL"));
    CHECK_FALSE(wears_no_tx(simulator, "FIX"));
    CHECK(reads_in(simulator.panel(), "NO FIX", 40, 120, 160, 160, 2));
    CHECK(reads_in(simulator.panel(), "NO SIGNAL", 20, 140, 180, 175));
}

TEST_CASE("no tx glass: NO TX stays on the G meter when a lost fix returns without PPS") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    uint32_t now_ms = past_settling(simulator);
    while (simulator.product().screen().page() != go::Page::GMeter) now_ms = tap(simulator, now_ms);
    REQUIRE(simulator.product().screen().page() == go::Page::GMeter);

    simulator.world().set_fix(false);
    simulator.world().set_pps_locked(false);
    const uint32_t lost_dur_ms = timing::TransmitGate::kNoTxHoldMs + 6000;
    run_on(simulator, now_ms, lost_dur_ms);
    REQUIRE(wears_no_tx(simulator, "FIX"));

    simulator.world().set_fix(true);
    run_on(simulator, now_ms + lost_dur_ms + 5, 3000);
    CHECK(simulator.product().state().transmit.unmet() == timing::NoTx::Pps);
    CHECK_FALSE(simulator.product().state().transmit.on_air());
    CHECK(wears_no_tx(simulator, "PPS"));
}

TEST_CASE("no tx glass: nearby shows NO TX inside the GO row and keeps GO intact") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    uint32_t now_ms = past_settling(simulator);
    now_ms = tap(simulator, now_ms);
    REQUIRE(simulator.product().screen().page() == go::Page::Nearby);

    simulator.world().set_pps_locked(false);
    run_on(simulator, now_ms, timing::kPpsEdgeMaxAgeMs + timing::TransmitGate::kNoTxHoldMs + 3000);
    const int row_bottom = go::kNearbyUnitY + go::kNearbyLineHeight;
    CHECK(reads_at(simulator.panel(), go::kNearbyIdX, go::kNearbyUnitY, "GO", go::kNearbyScale));
    CHECK(reads_in(simulator.panel(), "NO TX PPS", 80, 0, go::kGlassWidth, row_bottom, 1, false));
}
