#include "core/events/link.h"
#include "core/timing/durable_write.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/menu.h"
#include "test/support/product_rig.h"
#include "test/support/settings_writes.h"

using namespace skyblip;
using namespace skyblip::settings_writes;

TEST_CASE("flash window: a change made inside a dwell is not written until the window opens") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    step_until(rig, rig.now_ms + static_cast<uint32_t>(adsl::kDirectStartMs) + 20);
    REQUIRE(published_phase(rig) >= adsl::kDirectStartMs);
    REQUIRE(rig.state().rf.plan.tx_allowed);
    const uint32_t before = writes(rig);

    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + timing::DurableWriteWindow::kSettleMs);
    CHECK(writes(rig) == before);

    const uint32_t at_ms = wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs);
    REQUIRE(at_ms != 0);
    const int phase = static_cast<int>(at_ms % 1000);
    CHECK(timing::DurableWriteWindow::free_at(rig.state().rf.plan, phase,
                                              timing::DurableWriteWindow::kWorstWriteMs));
    CHECK(rig.product.config_link().durable_writes().forced() == 0);
}

TEST_CASE("flash window: a settings write is placed at the instant it starts, not its pass") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    stand_on_the_ground(rig);
    const uint32_t before = writes(rig);
    change_alarm(rig, go::Alarm::Soft);
    rig.platform.clock().set_milliseconds(rig.now_ms);
    rig.product.config_link().tick(rig.now_ms);
    REQUIRE(rig.product.config_link().durable_writes().pending());

    constexpr int kLastWritePhaseMs = timing::dwell_of(timing::kUplinkWindowMs).end_ms -
                                      timing::kSwitchRetuneMs -
                                      static_cast<int>(timing::DurableWriteWindow::kWorstWriteMs);
    constexpr int kRanLongMs = 50;
    constexpr int kPassPhaseMs = kLastWritePhaseMs - kRanLongMs;
    const uint32_t pass_ms = rig.now_ms + 1000 + kPassPhaseMs;
    publish_dwell(rig, pass_ms, kPassPhaseMs);
    rig.platform.clock().set_milliseconds(pass_ms + kRanLongMs + 1);
    rig.product.config_link().tick(pass_ms);
    CHECK(writes(rig) == before);
    CHECK(rig.product.config_link().durable_writes().pending());

    publish_dwell(rig, pass_ms + 1000, kPassPhaseMs);
    rig.platform.clock().set_milliseconds(pass_ms + 1000 + kRanLongMs);
    rig.product.config_link().tick(pass_ms + 1000);
    CHECK(writes(rig) - before == 1);
    CHECK(rig.product.config_link().durable_writes().forced() == 0);
}

TEST_CASE("flash window: the radio's view of the second is stamped when its phase was read") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.pps().set_locked(false);
    uint64_t now_us = 10'000'000;
    rig.run_span_from_us(now_us, 200);
    REQUIRE_FALSE(rig.state().clock.pps_locked);

    constexpr uint32_t kRadioTurnMs = 40;
    const uint32_t pass_ms = rig.platform.clock().milliseconds() + 50;
    rig.platform.clock().set_milliseconds(pass_ms + kRadioTurnMs);
    rig.product.run_pass(pass_ms);

    const timing::DwellPhase& dwell = rig.state().rf.dwell;
    const uint32_t later_ms = pass_ms + 90;
    CHECK(dwell.at_ms == pass_ms + kRadioTurnMs);
    CHECK((dwell.phase_ms + static_cast<int>(later_ms - dwell.at_ms)) % 1000 ==
          static_cast<int>(later_ms % 1000));
}

TEST_CASE("flash window: six rapid changes are one write") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    const uint32_t before = writes(rig);

    for (int i = 0; i < 6; i++) {
        change_alarm(rig, i % 2 == 0 ? go::Alarm::Soft : go::Alarm::Off);
        step_until(rig, rig.now_ms + 120);
    }
    REQUIRE(rig.product.config_link().durable_writes().requests() == 6);

    REQUIRE(wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs) != 0);
    step_until(rig, rig.now_ms + 2000);
    CHECK(writes(rig) - before == 1);
    CHECK(rig.product.config_link().durable_writes().writes() == 1);

    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    go::Settings stored{};
    REQUIRE(go::from_blob(blob, count, stored) == Status::Ok);
    CHECK(stored.alarm == go::Alarm::Off);
}

TEST_CASE("flash window: a thumb stepping the alarm on the glass writes flash once") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    stand_on_the_ground(rig);

    rig.press();
    REQUIRE(rig.product.screen().mode() == go::Mode::Menu);
    rig.tap();

    while (rig.product.screen().menu_focus() != go::MenuRow::Alarm) rig.tap();

    const uint32_t before = writes(rig);
    const go::Alarm started_at = rig.settings().alarm;
    for (int press = 0; press < 5; press++) {
        rig.press();
        rig.run_for(120);
    }
    REQUIRE(rig.settings().alarm != started_at);
    REQUIRE(rig.product.config_link().durable_writes().requests() == 5);

    rig.run_for(3000);
    CHECK(writes(rig) - before == 1);
    CHECK(rig.product.config_link().durable_writes().forced() == 0);
}

TEST_CASE("flash window: a change is never held past the bound, at any phase") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);

    go::Alarm volume = go::Alarm::Off;
    for (int offset = 0; offset < 1000; offset += 70) {
        step_until(rig, (rig.now_ms / 1000 + 1) * 1000 + static_cast<uint32_t>(offset));
        const uint32_t asked_at = rig.now_ms;
        volume = volume == go::Alarm::Soft ? go::Alarm::Off : go::Alarm::Soft;
        change_alarm(rig, volume);
        const uint32_t at_ms = wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs);
        REQUIRE(at_ms != 0);
        CHECK(at_ms - asked_at <= timing::DurableWriteWindow::kDeferCeilingMs);
    }
    CHECK(rig.product.config_link().durable_writes().forced() == 0);
    CHECK(rig.product.config_link().durable_writes().worst_wait_ms() <
          timing::DurableWriteWindow::kDeferCeilingMs);
}

TEST_CASE("flash window: a change made on the ground is written promptly") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    stand_on_the_ground(rig);
    REQUIRE(rig.product.config_link().config().flight_state() == flight::FlightState::Ground);

    const uint32_t asked_at = rig.now_ms;
    change_alarm(rig, go::Alarm::Loud);
    const uint32_t at_ms = wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs);
    REQUIRE(at_ms != 0);
    CHECK(at_ms - asked_at >= timing::DurableWriteWindow::kSettleMs);
    CHECK(at_ms - asked_at <= timing::DurableWriteWindow::kSettleMs + 1000);
}

TEST_CASE("flash window: a change that ends where it started writes no flash") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    stand_on_the_ground(rig);
    change_alarm(rig, go::Alarm::Loud);
    REQUIRE(wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs) != 0);

    const uint32_t before = writes(rig);
    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + 100);
    change_alarm(rig, go::Alarm::Loud);
    step_until(rig, rig.now_ms + 3000);
    CHECK(writes(rig) == before);
    CHECK_FALSE(rig.product.config_link().durable_writes().pending());
}

TEST_CASE("flash window: a pending change is flushed on the way to power off") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    step_until(rig, rig.now_ms + static_cast<uint32_t>(adsl::kDirectStartMs) + 20);
    REQUIRE(rig.state().rf.plan.tx_allowed);

    const uint32_t before = writes(rig);
    change_alarm(rig, go::Alarm::Soft);
    step_one(rig);
    REQUIRE(writes(rig) == before);
    REQUIRE(rig.product.config_link().durable_writes().pending());

    rig.product.shutdown().request(power::ShutdownReason::LinkRequest, rig.now_ms);
    step_one(rig);
    REQUIRE(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK(writes(rig) - before == 1);
    CHECK_FALSE(rig.product.config_link().durable_writes().pending());
    CHECK(rig.product.config_link().durable_writes().forced() == 0);
}

TEST_CASE("flash window: the write counters are readable over the companion link") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    stand_on_the_ground(rig);
    change_alarm(rig, go::Alarm::Soft);
    REQUIRE(wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs) != 0);

    rig.platform.link().clear();
    rig.send("{\"command\":\"flash\"}");
    step_until(rig, rig.now_ms + 100);
    const std::string reply = rig.last_on(events::Endpoint::Config);
    REQUIRE_FALSE(reply.empty());
    CHECK(reply.find("\"command\":\"flash\"") != std::string::npos);
    CHECK(reply.find("\"writes\":1") != std::string::npos);
    CHECK(reply.find("\"forced\":0") != std::string::npos);
    CHECK(reply.find("\"worst_wait_ms\":") != std::string::npos);
    CHECK(reply.find("\"budget_ms\":92") != std::string::npos);
    CHECK(reply.find("\"bound_ms\":3000") != std::string::npos);
}

TEST_CASE("flash window: a hundred patches cost one write") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    const uint32_t before = writes(rig);
    REQUIRE(rig.settings().alarm == go::Alarm::Loud);

    for (int i = 0; i < 100; i++) {
        change_alarm(rig, i % 2 == 0 ? go::Alarm::Off : go::Alarm::Soft);
        step_one(rig);
    }
    CHECK(rig.product.config_link().durable_writes().requests() == 100);
    CHECK(writes(rig) == before);

    REQUIRE(wait_for_write(rig, timing::DurableWriteWindow::kDeferCeilingMs) != 0);
    step_until(rig, rig.now_ms + 2000);
    CHECK(writes(rig) - before == 1);
    CHECK(rig.product.config_link().durable_writes().writes() == 1);

    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    go::Settings stored{};
    REQUIRE(go::from_blob(blob, count, stored) == Status::Ok);
    CHECK(stored.alarm == go::Alarm::Soft);
}

TEST_CASE("flash window: a write the store refused is retried until it lands") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    rig.platform.key_value().refuse_writes = true;
    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + 4 * timing::DurableWriteWindow::kDeferCeilingMs);
    CHECK(rig.product.config_link().failed_writes() > 0);
    CHECK(rig.product.config_link().durable_writes().forced() <= 4);
    CHECK(rig.product.config_link().durable_writes().pending());

    rig.platform.key_value().refuse_writes = false;
    step_until(rig, rig.now_ms + 2 * timing::DurableWriteWindow::kDeferCeilingMs);
    CHECK_FALSE(rig.product.config_link().durable_writes().pending());
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    go::Settings stored{};
    REQUIRE(go::from_blob(blob, count, stored) == Status::Ok);
    CHECK(stored.alarm == go::Alarm::Soft);
}

TEST_CASE("flash window: a refused write is neither a write nor a change on the bench") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    const timing::DurableWriteWindow& window = rig.product.config_link().durable_writes();
    const uint32_t requests_before = window.requests();
    const uint32_t writes_before = window.writes();
    rig.platform.key_value().refuse_writes = true;
    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + 4 * timing::DurableWriteWindow::kDeferCeilingMs);
    REQUIRE(rig.product.config_link().failed_writes() > 1);
    CHECK(window.writes() == writes_before);

    rig.platform.key_value().refuse_writes = false;
    step_until(rig, rig.now_ms + 2 * timing::DurableWriteWindow::kDeferCeilingMs);
    CHECK(window.writes() == writes_before + 1);
    CHECK(window.requests() == requests_before + 1);
}

TEST_CASE("flash window: a store that did not mount is never written, and nothing is owed to it") {
    Rig rig;
    rig.platform.key_value().refuse_mount = true;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + 2 * timing::DurableWriteWindow::kDeferCeilingMs);
    CHECK(rig.platform.key_value().writes() == 0);
    CHECK(rig.product.config_link().failed_writes() == 0);
    CHECK_FALSE(rig.product.config_link().durable_writes().pending());
}
