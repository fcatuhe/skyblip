#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "core/events/rf.h"
#include "core/model/band.h"
#include "core/timing/channel.h"
#include "core/timing/slot.h"
#include "core/timing/transmit.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/identity.h"
#include "products/skyblip_go/services/traffic.h"
#include "products/skyblip_go/settings.h"
#include "simulator/simulator.h"
#include "test/support/armings_rig.h"

using namespace skyblip;

namespace {

constexpr timing::Window kSlot0Dwell = timing::dwell_of(timing::kWindowAMs);
constexpr timing::Window kSlot1Dwell = timing::dwell_of(timing::kWindowBMs);

uint32_t tuned_khz(const models::Sx1262& chip) { return (chip.frequency_hz + 500) / 1000; }

}

TEST_CASE("rf: a plan that could only run inside the flying dwell is refused, not queued") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    ports::RfPlan flying{};
    flying.mode = ports::RfMode::RxMBand;
    flying.frequency_hz = adsl::kMBand0Hz;
    flying.start_us = 400000;
    flying.end_us = 799000;
    REQUIRE(rf.arm(flying) == Status::Ok);
    for (uint32_t now_ms = 400; now_ms <= 450; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    REQUIRE(tuned_khz(chip) == adsl::kMBand0Hz / 1000);

    ports::RfPlan next = flying;
    next.frequency_hz = adsl::kMBand1Hz;
    next.start_us = 800000;
    next.end_us = 1200000;
    REQUIRE(rf.arm(next) == Status::Ok);

    const uint8_t frame[adsl::Packet::kTxBytes] = {0x72, 0x4B};
    ports::RfPlan stranded = flying;
    stranded.frequency_hz = adsl::kMBand1Hz;
    stranded.start_us = 455000;
    stranded.tx = frame;
    stranded.tx_bytes = sizeof(frame);
    stranded.tx_at_us = 600000;
    CHECK(rf.arm(stranded) == Status::WouldBlock);

    ports::RfPlan listening = flying;
    listening.frequency_hz = adsl::kMBand1Hz;
    listening.start_us = 455000;
    listening.end_us = 600000;
    CHECK(rf.arm(listening) == Status::WouldBlock);

    for (uint32_t now_ms = 460; now_ms <= 790; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(tuned_khz(chip) == adsl::kMBand0Hz / 1000);
    CHECK_FALSE(chip.tx_pending);

    for (uint32_t now_ms = 800; now_ms <= 850; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(tuned_khz(chip) == adsl::kMBand1Hz / 1000);
    int missed = 0;
    events::RfEvent event{};
    while (events.pop(event))
        if (event.type == events::RfEventType::Missed) missed++;
    CHECK(missed == 0);
}

TEST_CASE("rf: a queued dwell is switched into when the one before it ends, ahead of its start") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    const timing::Window uplink_dwell = timing::dwell_of(timing::kUplinkWindowMs);
    ports::RfPlan uplink{};
    uplink.mode = ports::RfMode::RxOBand;
    uplink.frequency_hz = adsl::kOBandHz;
    uplink.start_us = static_cast<uint64_t>(uplink_dwell.start_ms) * 1000;
    uplink.end_us = static_cast<uint64_t>(uplink_dwell.end_ms) * 1000;
    ports::RfPlan slot0 = uplink;
    slot0.mode = ports::RfMode::RxMBand;
    slot0.frequency_hz = adsl::kMBand0Hz;
    slot0.start_us = static_cast<uint64_t>(kSlot0Dwell.start_ms) * 1000;
    slot0.end_us = static_cast<uint64_t>(kSlot0Dwell.end_ms) * 1000;
    clock.set_milliseconds(uplink_dwell.start_ms);
    REQUIRE(rf.arm(uplink) == Status::Ok);
    REQUIRE(rf.arm(slot0) == Status::Ok);
    rf.service(uplink_dwell.start_ms);
    REQUIRE(tuned_khz(chip) == adsl::kOBandHz / 1000);

    clock.set_milliseconds(uplink_dwell.end_ms);
    rf.service(uplink_dwell.end_ms);
    CHECK(tuned_khz(chip) == adsl::kMBand0Hz / 1000);
    CHECK(chip.receiving);
    CHECK(rf.switching().late_starts == 0);
    const ports::RfSwitch& change = rf.switching().last;
    CHECK(change.from == ports::RfMode::RxOBand);
    CHECK(change.to == ports::RfMode::RxMBand);
    CHECK(change.margin_us() == timing::kSwitchRetuneMs * 1000);
    CHECK(change.gap_us() == 0);
}

TEST_CASE("rf: a dwell armed ahead and reached after its start is counted late") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    ports::RfPlan slot1{};
    slot1.mode = ports::RfMode::RxMBand;
    slot1.frequency_hz = adsl::kMBand1Hz;
    slot1.start_us = 800000;
    slot1.end_us = 1200000;
    clock.set_milliseconds(500);
    REQUIRE(rf.arm(slot1) == Status::Ok);
    clock.set_milliseconds(810);
    rf.service(810);

    CHECK(tuned_khz(chip) == adsl::kMBand1Hz / 1000);
    CHECK(rf.switching().late_starts == 1);
    CHECK(rf.switching().last.late_start());
    CHECK(rf.switching().last.margin_us() == -10000);
}

TEST_CASE("rf: every dwell is handed over whole, never as a stub inside a guard") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    for (int phase = 0; phase < 2000; phase++) armings.tick_in(phase / 1000, phase % 1000);

    REQUIRE(armings.rf.handed >= 6);
    for (uint32_t i = 0; i < armings.rf.handed; i++) {
        const ports::RfPlan& plan = armings.rf.plans[i];
        CHECK(plan.end_us - plan.start_us >= 190000);
    }
}

TEST_CASE("rf: the next dwell is armed ahead of its edge, at the edge the latched PPS names") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    for (int phase = 0; phase < 2000; phase += 7) armings.tick_in(phase / 1000, phase % 1000);

    int slot1_dwells = 0;
    for (uint32_t i = 1; i < armings.rf.handed; i++) {
        const ports::RfPlan& plan = armings.rf.plans[i];
        CHECK(armings.rf.armed_at_us[i] < plan.start_us);
        CHECK((plan.start_us - Armings::kEdgeUs) % 1000 == 0);
        if (plan.frequency_hz != adsl::kMBand1Hz) continue;
        slot1_dwells++;
        CHECK((plan.start_us - Armings::kEdgeUs) % 1000000 == kSlot1Dwell.start_ms * 1000u);
        CHECK(plan.end_us - plan.start_us == static_cast<uint32_t>(kSlot1Dwell.width_ms()) * 1000u);
    }
    CHECK(slot1_dwells >= 2);
}

TEST_CASE("rf: a slot 1 burst decided while slot 0 flies is queued with its dwell") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.ready_to_transmit(1001);
    armings.state.clock.utc_s = 1001;
    armings.state.clock.utc_edge_us = Armings::kEdgeUs;

    for (int phase = 0; phase < kSlot1Dwell.start_ms; phase += 10) armings.tick_at(phase);

    const ports::RfPlan* queued = nullptr;
    for (uint32_t i = 0; i < armings.rf.handed; i++)
        if (armings.rf.plans[i].frequency_hz == adsl::kMBand1Hz &&
            armings.rf.plans[i].tx != nullptr)
            queued = &armings.rf.plans[i];
    REQUIRE(queued != nullptr);
    CHECK(queued->start_us == Armings::kEdgeUs + kSlot1Dwell.start_ms * 1000u);
    CHECK(queued->tx_at_us >= queued->start_us);
    CHECK(queued->tx_at_us < Armings::kEdgeUs + 1000000);
}

TEST_CASE("rf: a pass that straddles a dwell edge keeps the dwell already queued for it") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    for (int phase = 0; phase < kSlot1Dwell.start_ms; phase += 10) armings.tick_at(phase);
    const uint32_t handed = armings.rf.handed;

    const uint64_t straddle_us = Armings::kEdgeUs + kSlot1Dwell.start_ms * 1000u - 10;
    armings.clock.set_microseconds(straddle_us);
    armings.clock.creep_us = 5;
    armings.radio.tick(static_cast<uint32_t>(straddle_us / 1000));
    armings.clock.creep_us = 0;
    armings.tick_at(kSlot1Dwell.start_ms + 10);

    CHECK(armings.rf.aborts == 0);
    REQUIRE(armings.rf.handed > handed);
    for (uint32_t i = handed; i < armings.rf.handed; i++)
        CHECK(armings.rf.plans[i].frequency_hz != adsl::kMBand1Hz);
}

TEST_CASE("rf: a burst whose gates clear inside the dwell is armed into that dwell") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.state.own.utc_valid = true;
    armings.state.own.tx_settled = true;
    armings.state.own.flight_state = 2;
    armings.state.own.fix_dated = true;
    armings.solving = true;

    armings.tick_at(kSlot0Dwell.start_ms);
    const uint32_t armed_at_the_edge = armings.rf.arms;
    CHECK(armings.rf.last.tx == nullptr);

    armings.state.own.fix_valid = true;
    armings.tick_at(kSlot0Dwell.start_ms + 10);
    CHECK(armings.rf.arms == armed_at_the_edge + 1);
    REQUIRE(armings.rf.last.tx != nullptr);
    CHECK(armings.rf.last.tx_at_us >= armings.rf.last.start_us);
    CHECK(armings.rf.last.tx_at_us < armings.rf.last.end_us);

    for (int phase = kSlot0Dwell.start_ms + 20; phase < 790; phase += 10) armings.tick_at(phase);
    CHECK(armings.rf.arms == armed_at_the_edge + 1);
}

TEST_CASE("rf: a burst armed for the dwell in flight goes out in it") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    ports::RfPlan dwell{};
    dwell.mode = ports::RfMode::RxMBand;
    dwell.frequency_hz = adsl::kMBand0Hz;
    dwell.start_us = 400000;
    dwell.end_us = 799000;
    REQUIRE(rf.arm(dwell) == Status::Ok);
    for (uint32_t now_ms = 400; now_ms <= 450; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }

    const uint8_t frame[adsl::Packet::kTxBytes] = {0x72, 0x4B};
    ports::RfPlan burst = dwell;
    burst.start_us = 455000;
    burst.tx = frame;
    burst.tx_bytes = sizeof(frame);
    burst.tx_at_us = 600000;
    REQUIRE(rf.arm(burst) == Status::Ok);

    uint8_t on_air[events::kRfEventBytes];
    uint8_t on_air_bytes = 0;
    for (uint32_t now_ms = 460; now_ms <= 800; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
        if (chip.take_tx(on_air, on_air_bytes)) chip.signal_tx_done();
    }

    CHECK(on_air_bytes > 0);
    CHECK(tuned_khz(chip) == adsl::kMBand0Hz / 1000);
    int sent = 0, missed = 0;
    events::RfEvent event{};
    while (events.pop(event)) {
        if (event.type == events::RfEventType::TxDone) sent++;
        if (event.type == events::RfEventType::Missed) missed++;
    }
    CHECK(sent == 1);
    CHECK(missed == 0);
}

TEST_CASE("rf: a plan the radio refuses is a burst that never armed, not one that went missing") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.ready_to_transmit(1000);
    armings.rf.refuse = true;

    armings.tick_at(kSlot0Dwell.start_ms);

    REQUIRE(armings.rf.with_tx >= 1);
    REQUIRE(armings.state.radio_log.count() == 1);
    CHECK(armings.state.radio_log.newest(0).verdict == radio::Verdict::Unarmed);
    CHECK(armings.state.rf.timing_statistics.missed() == 1);
}

TEST_CASE("rf: the hour's air-time budget holding a burst is said once, and counted every time") {
    Armings armings;
    armings.clock.set_microseconds(Armings::kEdgeUs);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.ready_to_transmit(1000);

    for (int i = 0; i < 7202; i++) {
        armings.state.air.tx_ok++;
        armings.tick_at(100);
    }
    REQUIRE(armings.state.radio_log.count() == 0);

    armings.state.own.utc_s += 2;
    armings.tick_at(kSlot0Dwell.start_ms);

    REQUIRE(armings.state.radio_log.count() == 1);
    CHECK(armings.state.radio_log.newest(0).verdict == radio::Verdict::Held);
    CHECK(armings.state.radio_log.newest(0).band == model::Band::M);
    CHECK(armings.state.rf.timing_statistics.refused() == 1);

    armings.state.own.utc_s += 2;
    armings.state.own.fix_at_ms = static_cast<uint32_t>((Armings::kEdgeUs + 1000000) / 1000);
    armings.tick_in(1, 205);
    armings.tick_in(1, kSlot0Dwell.start_ms);

    CHECK(armings.state.radio_log.count() == 1);
    CHECK(armings.state.rf.timing_statistics.refused() == 2);
}
