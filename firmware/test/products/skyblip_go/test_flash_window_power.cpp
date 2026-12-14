#include "core/events/link.h"
#include "core/timing/durable_write.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/menu.h"
#include "test/support/product_rig.h"
#include "test/support/settings_writes.h"

using namespace skyblip;
using namespace skyblip::settings_writes;

TEST_CASE("flash window: a change is held, not written, while the cell is critical") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv = 3400;
    rig.seconds(5, 0, 0);
    REQUIRE(rig.state().power.level == power::PowerLevel::Critical);

    const uint32_t before = writes(rig);
    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + timing::DurableWriteWindow::kDeferCeilingMs + 2000);
    CHECK(writes(rig) == before);
    CHECK(rig.product.config_link().refused_writes() == 1);
    CHECK(rig.product.config_link().holding_for_power());
    CHECK(rig.product.config_link().durable_writes().requests() == 0);
    CHECK(rig.product.config_link().durable_writes().forced() == 0);

    rig.platform.battery().external_power = true;
    rig.seconds(3, 0, 0);
    REQUIRE(rig.state().power.level == power::PowerLevel::Normal);
    CHECK_FALSE(rig.product.config_link().holding_for_power());
    CHECK(writes(rig) - before == 1);
    CHECK(rig.product.config_link().durable_writes().forced() == 0);

    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    go::Settings stored{};
    REQUIRE(go::from_blob(blob, count, stored) == Status::Ok);
    CHECK(stored.alarm == go::Alarm::Soft);
}

TEST_CASE("flash window: a cell at its cutoff powers off without touching the settings") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv = 3400;
    rig.seconds(5, 0, 0);
    REQUIRE(rig.state().power.level == power::PowerLevel::Critical);
    const uint32_t before = writes(rig);

    change_alarm(rig, go::Alarm::Soft);
    rig.seconds(2, 0, 0);
    REQUIRE(writes(rig) == before);

    rig.platform.battery().divider_mv = 3100;
    rig.seconds(5, 0, 0);
    REQUIRE(rig.product.shutdown().reason() == power::ShutdownReason::LowBattery);
    REQUIRE(rig.product.shutdown().phase() != power::ShutdownPhase::Running);
    CHECK(writes(rig) == before);
    CHECK(rig.product.config_link().refused_writes() == 1);
    CHECK(rig.product.config_link().holding_for_power());
}

TEST_CASE("flash window: a healthy cell flushes the change it was holding") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig);
    step_until(rig, rig.now_ms + static_cast<uint32_t>(adsl::kDirectStartMs) + 20);
    REQUIRE(rig.state().rf.plan.tx_allowed);
    const uint32_t before = writes(rig);

    change_alarm(rig, go::Alarm::Soft);
    step_one(rig);
    REQUIRE(writes(rig) == before);

    rig.product.shutdown().request(power::ShutdownReason::LinkRequest, rig.now_ms);
    step_one(rig);
    CHECK(writes(rig) - before == 1);
    CHECK(rig.product.config_link().refused_writes() == 0);
}

TEST_CASE("flash window: a fired power-failure comparator stops settings writes") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    stand_on_the_ground(rig);
    REQUIRE(rig.state().power.level == power::PowerLevel::Normal);

    const uint32_t before = writes(rig);
    rig.platform.system_power().supply_warning = true;
    step_one(rig);
    CHECK(rig.product.power().cutoff_monitor().supply_warned());
    CHECK(rig.product.power().supply_warnings() == 1);
    step_until(rig, rig.now_ms + 200);
    CHECK(rig.product.power().supply_warnings() == 1);

    change_alarm(rig, go::Alarm::Soft);
    step_until(rig, rig.now_ms + timing::DurableWriteWindow::kDeferCeilingMs + 2000);
    CHECK(writes(rig) == before);
    CHECK_FALSE(rig.product.power().cutoff_monitor().may_write(power::DurableWrite::Settings));
    CHECK(rig.product.power().cutoff_monitor().may_write(power::DurableWrite::FlightRecord));
}
