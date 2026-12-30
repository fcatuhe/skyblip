#include <initializer_list>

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
#include "test/support/fresh_fix.h"
#include "test/support/rf_pass_rig.h"

using namespace skyblip;

TEST_CASE("rf: the SetTx timeout is the transmit watchdog, and the next dwell is the backstop") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    REQUIRE(radio.begin() == Status::Ok);
    parts::RadioConfig config{};
    config.frequency_hz = adsl::kMBand0Hz;
    config.sync = protocol::kSharedSync;
    config.sync_bits = protocol::kSharedSyncBits;
    config.payload_bytes = protocol::kRxChipBytes;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);

    uint8_t frame[adsl::kFrameBytes] = {0};
    REQUIRE(radio.transmit(frame, sizeof(frame)) == Status::Ok);
    const uint32_t timeout_ms = chip.tx_timeout_ticks * parts::sx1262::kTimeoutStepNs / 1000000u;
    CHECK(timeout_ms > 0);
    CHECK(timeout_ms < static_cast<uint32_t>(timing::dwell_of(timing::kWindowAMs).width_ms()));

    config.frequency_hz = adsl::kMBand1Hz;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.standby);
    CHECK_FALSE(chip.receiving);
    CHECK(radio.mode() == parts::RadioMode::Standby);
    CHECK(chip.fault == models::Sx1262::Fault::None);
}

TEST_CASE("rf: a radio that will not answer over SPI is an absent capability, not a quiet one") {
    platform::host::Platform fitted_platform;
    go::Product<platform::host::Platform> fitted{fitted_platform};
    CHECK(fitted.setup() == Status::Ok);
    CHECK(ports::has(fitted.capabilities(), ports::Capability::Rf));
    CHECK(fitted.flyable());

    platform::host::Platform dead_platform;
    dead_platform.chips().radio.miso_dead = true;
    go::Product<platform::host::Platform> dead{dead_platform};
    CHECK(dead.setup() == Status::Down);
    CHECK_FALSE(ports::has(dead.capabilities(), ports::Capability::Rf));
    CHECK_FALSE(dead.flyable());
    CHECK(ports::has(ports::without(go::kRequired, dead.capabilities()), ports::Capability::Rf));
}

TEST_CASE("rf: the transmit instant is measured from the latched edge, not from a stale phase") {
    for (uint32_t lag_ms : {0u, 4u, 9u}) {
        Pass pass;
        REQUIRE(pass.begin() == Status::Ok);

        const uint64_t edge_us = 2000000;
        pass.poll_clock(edge_us + 460450);
        const uint64_t at_service_us = edge_us + 460450 + lag_ms * 1000;
        const uint32_t now_ms = static_cast<uint32_t>(at_service_us / 1000);
        pass.services_at(at_service_us);

        const timing::SlotPlan plan = timing::Scheduler{}.plan(500, pass.state.clock);
        const timing::Transmitter::Attempt wanted =
            pass.radio_service.transmitter().attempt(plan, 2, now_ms, true, kFixSolvedAtSecondEnd);
        REQUIRE(wanted.go);
        const uint64_t wanted_us = edge_us + static_cast<uint64_t>(wanted.at_ms) * 1000;

        pass.executor_until(edge_us + 800000);
        REQUIRE(pass.first_tx_us != 0);
        const int64_t error_us =
            static_cast<int64_t>(pass.first_tx_us) - static_cast<int64_t>(wanted_us);
        CAPTURE(lag_ms);
        CAPTURE(error_us);
        CHECK(error_us >= 0);
        CHECK(error_us < timing::kSwitchRetuneMs * 1000);
        CHECK(error_us < 1000);
    }
}

TEST_CASE("rf: a burst at the end of a second is dated in the second it happened in") {
    Pass pass;
    REQUIRE(pass.begin() == Status::Ok);

    const uint64_t edge_us = 12'000'000;
    pass.state.own.utc_s = 45296;
    pass.state.clock.pps_locked = true;
    pass.state.clock.utc_s = 45296;
    pass.state.clock.utc_edge_us = edge_us;
    pass.state.clock.pps_edge_us = edge_us;

    events::RfEvent burst{};
    burst.type = events::RfEventType::CrcError;
    burst.band = model::Band::M;
    burst.frequency_hz = adsl::kMBand1Hz;
    burst.at_us = edge_us + 954'000;
    burst.rssi_dbm = -101;
    burst.rssi_valid = true;
    pass.bus.rf.push(burst);

    timing::carry_utc_to_edge(pass.state.clock, edge_us + 1'000'000);
    const uint64_t drained_us = edge_us + 1'010'000;
    pass.platform.clock().set_microseconds(drained_us);
    pass.traffic_service.tick(static_cast<uint32_t>(drained_us / 1000));

    REQUIRE(pass.state.radio_log.count() == 1);
    const radio::Entry& row = pass.state.radio_log.newest(0);
    CHECK(row.at_s == 45296);
    CHECK(row.into_ms == 954);
    CHECK(row.channel == 1);
    CHECK(row.rssi_valid);
    CHECK(row.rssi_dbm == -101);
}

TEST_CASE("rf: a receiver that hears nothing is reinitialised by the executor that owns it") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    ports::RfPlan plan{};
    plan.mode = ports::RfMode::RxMBand;
    plan.frequency_hz = adsl::kMBand0Hz;
    plan.start_us = 0;
    plan.end_us = 400000;
    REQUIRE(rf.arm(plan) == Status::Ok);

    const uint32_t deadline_ms = runtime::kRadioRxSilenceCeilingMs;
    for (uint32_t now_ms = 0; now_ms < deadline_ms; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(radio.reinitialisations() == 0);
    for (uint32_t now_ms = deadline_ms; now_ms <= deadline_ms + 100; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(radio.reinitialisations() == 1);
    CHECK(radio.mode() == parts::RadioMode::Rx);

    uint8_t burst[adsl::kFrameBytes] = {0};
    chip.queue_rx(burst, sizeof(burst));
    for (uint32_t now_ms = deadline_ms + 100; now_ms <= 2 * deadline_ms; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(radio.reinitialisations() == 1);
}

TEST_CASE("rf: a receiver re-armed every dwell is still reinitialised when it hears nothing") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    for (uint32_t now_ms = 0; now_ms <= runtime::kRadioRxSilenceCeilingMs + 1000; now_ms += 10) {
        if (now_ms % 400 == 0) {
            ports::RfPlan plan{};
            plan.mode = ports::RfMode::RxMBand;
            plan.frequency_hz = adsl::kMBand0Hz;
            plan.start_us = static_cast<uint64_t>(now_ms) * 1000;
            plan.end_us = plan.start_us + 390000;
            REQUIRE(rf.arm(plan) == Status::Ok);
        }
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(radio.reinitialisations() == 1);
    CHECK(rf.armed_count() > runtime::kRadioRxSilenceCeilingMs / 400);
}

TEST_CASE("rf: a reinitialisation that failed is tried again a rope later") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    ports::RfPlan plan{};
    plan.mode = ports::RfMode::RxMBand;
    plan.frequency_hz = adsl::kMBand0Hz;
    plan.start_us = 0;
    plan.end_us = 400000;
    REQUIRE(rf.arm(plan) == Status::Ok);
    for (uint32_t now_ms = 0; now_ms <= 400; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    REQUIRE(radio.mode() == parts::RadioMode::Rx);

    chip.miso_dead = true;
    for (uint32_t now_ms = 410; now_ms <= 2 * runtime::kRadioRxSilenceCeilingMs + 1000;
         now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(radio.reinitialisations() >= 2);
}

TEST_CASE("rf: an executor that never started reads parked") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    CHECK(rf.parked());

    chip.miso_dead = true;
    REQUIRE(rf.begin() != Status::Ok);
    CHECK(rf.parked());

    chip.miso_dead = false;
    REQUIRE(rf.begin() == Status::Ok);
    CHECK_FALSE(rf.parked());
}

TEST_CASE("rf: after the shutdown park, the radio does no recovery or reinitialisation") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    ports::RfPlan plan{};
    plan.mode = ports::RfMode::RxMBand;
    plan.frequency_hz = adsl::kMBand0Hz;
    plan.start_us = 0;
    plan.end_us = 400000;
    REQUIRE(rf.arm(plan) == Status::Ok);
    uint32_t now_ms = 0;
    for (; now_ms <= 400; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    REQUIRE(radio.mode() == parts::RadioMode::Rx);

    chip.miso_dead = true;
    for (; now_ms <= runtime::kRadioRxSilenceCeilingMs + 1000; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    REQUIRE(radio.reinitialisations() >= 1);
    chip.miso_dead = false;

    CHECK_FALSE(rf.parked());
    rf.sleep();
    CHECK(rf.parked());
    REQUIRE(chip.sleeping);
    const uint32_t reinitialisations = radio.reinitialisations();
    for (uint32_t until = now_ms + 2 * runtime::kRadioRxSilenceCeilingMs; now_ms <= until;
         now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    CHECK(radio.reinitialisations() == reinitialisations);
    CHECK(chip.sleeping);
    plan.start_us = static_cast<uint64_t>(now_ms) * 1000;
    plan.end_us = plan.start_us + 400000;
    CHECK(rf.arm(plan) == Status::Down);
}

TEST_CASE("rf: a dwell whose radio would not configure keys nothing, and says so") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    const uint8_t frame[adsl::Packet::kTxBytes] = {0x72, 0x4B};
    ports::RfPlan plan{};
    plan.mode = ports::RfMode::RxMBand;
    plan.frequency_hz = adsl::kMBand1Hz;
    plan.start_us = 400000;
    plan.end_us = 799000;
    plan.tx = frame;
    plan.tx_bytes = sizeof(frame);
    plan.tx_at_us = 600000;
    REQUIRE(rf.arm(plan) == Status::Ok);

    chip.busy_stuck = true;
    for (uint32_t now_ms = 390; now_ms <= 410; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    chip.busy_stuck = false;
    for (uint32_t now_ms = 420; now_ms <= 800; now_ms += 10) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }

    CHECK_FALSE(chip.saw_command(parts::sx1262::kSetTx));
    events::RfEvent event{};
    bool missed = false;
    while (events.pop(event)) missed = missed || event.type == events::RfEventType::Missed;
    CHECK(missed);
}

TEST_CASE("rf: a burst whose dwell runs past the flying dwell never joins the shorter dwell") {
    models::Sx1262 chip;
    parts::Sx1262 radio(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin);
    platform::host::Clock clock;
    bus::Queue<events::RfEvent, 8> events;
    platform::host::Rf rf(radio, clock, events);
    REQUIRE(rf.begin() == Status::Ok);

    const uint8_t frame[adsl::Packet::kTxBytes] = {0x72, 0x4B};
    ports::RfPlan first{};
    first.mode = ports::RfMode::RxOBand;
    first.frequency_hz = adsl::kOBandHz;
    first.start_us = 220000;
    first.end_us = 237000;
    first.tx = frame;
    first.tx_bytes = sizeof(frame);
    first.tx_at_us = 223000;
    first.tx_last_key_us = 225000;
    REQUIRE(rf.arm(first) == Status::Ok);

    chip.rssi_dbm = -50;
    for (uint32_t now_ms = 215; now_ms <= 222; now_ms++) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
    }
    events::RfEvent busy{};
    REQUIRE(events.pop(busy));
    REQUIRE(busy.type == events::RfEventType::Busy);

    ports::RfPlan deferred = first;
    deferred.start_us = 228000;
    deferred.tx_at_us = 231000;
    deferred.tx_last_key_us = 233000;
    deferred.end_us = 245000;
    REQUIRE(rf.arm(deferred) == Status::Ok);

    chip.rssi_dbm = -110;
    bool cut_mid_tx = false;
    uint32_t keyed_ms = 0;
    for (uint32_t now_ms = 223; now_ms <= 246; now_ms++) {
        clock.set_milliseconds(now_ms);
        rf.service(now_ms);
        uint8_t sent[255];
        uint8_t bytes = 0;
        if (keyed_ms == 0 && chip.take_tx(sent, bytes)) keyed_ms = now_ms;
        if (keyed_ms != 0 && now_ms == keyed_ms + 9) chip.signal_tx_done();
        events::RfEvent event{};
        while (events.pop(event)) {
            if (event.type == events::RfEventType::Missed && keyed_ms != 0 && now_ms < keyed_ms + 9)
                cut_mid_tx = true;
        }
    }
    CHECK_FALSE(cut_mid_tx);
    CHECK(keyed_ms == 0);
}
