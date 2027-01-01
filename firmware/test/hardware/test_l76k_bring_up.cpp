#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "hardware/parts/l76k/l76k.h"
#include "hardware/parts/l76k/model.h"
#include "test/support/l76k_rig.h"

using namespace skyblip;

TEST_CASE("l76k: bring-up configures constellations, sentences, dynamic model and rate") {
    models::L76k chip;
    chip.solution_period_ms = models::L76k::kFactoryPeriodMs;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);

    run(gnss, chip, 0, kBringUpLeadMs + 1000);

    CHECK(chip.commands_seen == parts::L76k::kCommandCount + 1);
    CHECK(chip.commands_rejected == 0);
    CHECK(chip.constellations == 7);
    CHECK(chip.sentence_set_applied);
    CHECK(chip.aviation_dynamic_model());
    CHECK(chip.solution_period_ms == parts::L76k::kFactorySolutionPeriodMs);

    run(gnss, chip, kBringUpLeadMs + 1010, kConfiguredMs);
    CHECK(gnss.solving_half_seconds());
    CHECK(chip.commands_seen == parts::L76k::kCommandCount + 2 + parts::L76k::kRateCommandCount);
    CHECK(chip.commands_rejected == 0);
    CHECK(chip.solution_period_ms == parts::L76k::kSolutionPeriodMs);
}

TEST_CASE("l76k: 2 Hz is asked for only once the receiver answers at 115200") {
    models::L76k chip;
    chip.asleep = true;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);

    run(gnss, chip, 0, kConfiguredMs);

    CHECK(chip.heard() == "WAKE,PCAS06,PCAS04,PCAS03,PCAS11,PCAS02,PCAS01,PCAS02,PCAS03,");
    CHECK(chip.baud == parts::L76k::kTargetBaudRate);
    CHECK(chip.solution_period_ms == parts::L76k::kSolutionPeriodMs);
    CHECK(gnss.solving_half_seconds());
}

TEST_CASE("l76k: at 2 Hz GGA and RMC close every solution, and GSA comes once a second") {
    models::L76k chip;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    run(gnss, chip, 0, kConfiguredMs);
    REQUIRE(gnss.solving_half_seconds());

    CHECK(chip.gga_enabled);
    CHECK(chip.rmc_enabled);
    CHECK(chip.gsa_every == parts::L76k::kGsaPeriodSolutions);
    CHECK_FALSE(chip.gll_enabled);
    CHECK_FALSE(chip.vtg_enabled);
    CHECK_FALSE(chip.gsv_enabled());
    CHECK(gnss.solution().vdop_e2 == chip.vdop_e2);
    CHECK(gnss.sky().in_use() > 0);
}

TEST_CASE("l76k: the receiver is woken, then identified, then configured, in that order") {
    models::L76k chip;
    chip.asleep = true;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);

    run(gnss, chip, 0, kBringUpLeadMs + 1000);

    CHECK(chip.heard() == "WAKE,PCAS06,PCAS04,PCAS03,PCAS11,PCAS02,");
    CHECK(chip.wake_bytes == 1);
    CHECK(gnss.identified());
    CHECK(std::string(gnss.firmware_version()) == "URANUS5,V5.1.0.0");
}

TEST_CASE("l76k: a cold receiver eats whatever is said in the first 500 ms") {
    models::L76k chip;
    chip.asleep = true;
    chip.tick(0);

    const char* first = "$PCAS04,7*1E\r\n";
    chip.write(reinterpret_cast<const uint8_t*>(first), std::strlen(first));
    CHECK(chip.constellations == 0);
    CHECK(chip.deaf_bytes > 0);

    chip.tick(models::L76k::kWakeMs - 10);
    chip.write(reinterpret_cast<const uint8_t*>(first), std::strlen(first));
    CHECK(chip.constellations == 0);

    chip.tick(models::L76k::kWakeMs);
    chip.write(reinterpret_cast<const uint8_t*>(first), std::strlen(first));
    CHECK(chip.constellations == 7);
}

TEST_CASE("l76k: an unidentified receiver is still configured, and still says so") {
    models::L76k chip;
    chip.answers_identification = false;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);

    run(gnss, chip, 0, kConfiguredMs);

    CHECK_FALSE(gnss.identified());
    CHECK(gnss.firmware_version()[0] == 0);
    CHECK(chip.aviation_dynamic_model());
    CHECK(gnss.configured());
}

TEST_CASE("l76k: a receiver that never obeys is reported degraded, not assumed good") {
    models::L76k chip;
    chip.accepts_commands = false;
    chip.solution_period_ms = models::L76k::kFactoryPeriodMs;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);

    run(gnss, chip, 0, 20000);

    CHECK(chip.commands_seen ==
          (parts::L76k::kCommandCount + 1) * uint32_t(parts::L76k::kMaxConfigAttempts));
    CHECK(chip.baud_changes == 0);
    CHECK(gnss.degraded());
    CHECK(gnss.recoveries() == 1);
    CHECK_FALSE(gnss.configured());
    CHECK(gnss.sentences() > 0);
}

TEST_CASE("l76k: a degraded part is configured again after 10 s, 30 s, then every 60 s") {
    models::L76k chip;
    chip.accepts_commands = false;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    run(gnss, chip, 0, 20000);
    REQUIRE(gnss.recoveries() == 1);

    run(gnss, chip, 20010, 50000);
    CHECK(gnss.recoveries() == 2);
    run(gnss, chip, 50010, 120000);
    CHECK(gnss.recoveries() == 3);
    run(gnss, chip, 120010, 300000);
    CHECK(gnss.recoveries() >= 5);
    CHECK_FALSE(gnss.configured());

    chip.accepts_commands = true;
    run(gnss, chip, 300010, 420000);
    CHECK(gnss.holds_rate());
}

TEST_CASE("l76k: a receiver that obeys is reported configured") {
    models::L76k chip;
    chip.solution_period_ms = models::L76k::kFactoryPeriodMs;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    CHECK(gnss.config_stage() == parts::L76k::ConfigStage::Idle);

    run(gnss, chip, 0, 10000);

    CHECK(gnss.configured());
    CHECK_FALSE(gnss.degraded());
}

TEST_CASE("l76k: bring-up raises the receiver and the port together") {
    models::L76k chip;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    REQUIRE(gnss.baud_rate() == parts::L76k::kFactoryBaudRate);

    run(gnss, chip, 0, kConfiguredMs);

    CHECK(gnss.configured());
    CHECK(gnss.baud_rate() == parts::L76k::kTargetBaudRate);
    CHECK(chip.baud == parts::L76k::kTargetBaudRate);
    CHECK(chip.port_baud() == parts::L76k::kTargetBaudRate);
    CHECK(gnss.solution().fix_valid);
    CHECK(gnss.solution().pps_latency_ms == parts::L76k::kBurstStartMs + parts::L76k::kBurstMs);
    CHECK(gnss.baud_raises() == 1);
    CHECK(gnss.raise_fallbacks() == 0);
}

TEST_CASE("l76k: a receiver that ignores the rate command is followed back down to 9600") {
    models::L76k chip;
    chip.refuses_baud_command = true;
    parts::L76k gnss(ports::SolutionRate::Second, chip, chip);

    run(gnss, chip, 0, kBringUpLeadMs + 3 * parts::L76k::kVerifyWindowMs);

    CHECK(chip.baud == parts::L76k::kFactoryBaudRate);
    CHECK(gnss.baud_rate() == parts::L76k::kFactoryBaudRate);
    CHECK(chip.port_baud() == parts::L76k::kFactoryBaudRate);
    CHECK(gnss.configured());
    CHECK(gnss.solution().fix_valid);
    CHECK(gnss.baud_raises() == 1);
    CHECK(gnss.raise_fallbacks() == 1);
    CHECK(chip.solution_period_ms == parts::L76k::kFactorySolutionPeriodMs);
    CHECK_FALSE(gnss.solving_half_seconds());
}

TEST_CASE("l76k: a port that cannot retune never moves the receiver") {
    models::L76k chip;
    parts::L76k gnss(ports::SolutionRate::Second, chip);

    run(gnss, chip, 0, kBringUpLeadMs + 2 * parts::L76k::kVerifyWindowMs);

    CHECK(chip.baud == parts::L76k::kFactoryBaudRate);
    CHECK(gnss.baud_rate() == parts::L76k::kFactoryBaudRate);
    CHECK(gnss.configured());
    CHECK(gnss.baud_raises() == 0);
    CHECK(chip.solution_period_ms == parts::L76k::kFactorySolutionPeriodMs);
}

TEST_CASE("l76k: asked for 2 Hz, a part held at 9600 is recovered, never settled at 1 Hz") {
    models::L76k chip;
    chip.refuses_baud_command = true;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);

    run(gnss, chip, 0, 120000);

    CHECK_FALSE(gnss.holds_rate());
    CHECK(gnss.recoveries() >= 2);
    CHECK(chip.sub_second_rate_asked == 0);
}

TEST_CASE("l76k: a receiver at the wrong baud is found, not written off") {
    models::L76k chip;
    chip.baud = 38400;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    REQUIRE(gnss.baud_rate() == parts::L76k::kFactoryBaudRate);

    run(gnss, chip, 0, 30000);

    CHECK(gnss.configured());
    CHECK_FALSE(gnss.degraded());
    CHECK(gnss.solution().fix_valid);
    CHECK(gnss.baud_rate() == parts::L76k::kTargetBaudRate);
    CHECK(chip.port_baud() == parts::L76k::kTargetBaudRate);
    CHECK(chip.baud_changes == 3);
}

TEST_CASE("l76k: without a retunable port, autobaud is a capability we do not have") {
    models::L76k chip;
    chip.baud = 38400;
    parts::L76k gnss(ports::SolutionRate::Half, chip);

    run(gnss, chip, 0, 30000);

    CHECK(gnss.baud_rate() == parts::L76k::kFactoryBaudRate);
    CHECK(chip.baud_changes == 0);
    CHECK(gnss.config_stage() == parts::L76k::ConfigStage::Probing);
    CHECK(gnss.sentences() == 0);
}

TEST_CASE("l76k: a factory reset is recoverable, and the configuration goes back") {
    models::L76k chip;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    run(gnss, chip, 0, kConfiguredMs);
    REQUIRE(gnss.configured());
    REQUIRE(chip.aviation_dynamic_model());

    gnss.request_restart(ports::Restart::Factory);
    uint32_t now_ms = kConfiguredMs + 10;
    chip.tick(now_ms);
    gnss.service(now_ms);
    CHECK(chip.factory_resets == 1);
    CHECK(chip.heard().rfind("PCAS10,") == chip.heard().size() - 7);
    CHECK_FALSE(chip.aviation_dynamic_model());
    CHECK(chip.solution_period_ms == models::L76k::kFactoryPeriodMs);
    CHECK(gnss.config_stage() == parts::L76k::ConfigStage::Restarting);

    run(gnss, chip, now_ms + 10, now_ms + 20000);
    CHECK(gnss.configured());
    CHECK(chip.aviation_dynamic_model());
    CHECK(chip.solution_period_ms == parts::L76k::kSolutionPeriodMs);

    CHECK_FALSE(gnss.solution().fix_valid);
    run(gnss, chip, now_ms + 20010, now_ms + models::L76k::kColdStartTtffMs + 3000);
    CHECK(gnss.solution().fix_valid);
}

TEST_CASE("l76k: a cold start keeps the configuration and loses only the almanac") {
    models::L76k chip;
    parts::L76k gnss(ports::SolutionRate::Half, chip, chip);
    run(gnss, chip, 0, kConfiguredMs);
    REQUIRE(gnss.solution().fix_valid);

    gnss.request_restart(ports::Restart::Cold);
    const uint32_t now_ms = kConfiguredMs + 10;
    chip.tick(now_ms);
    gnss.service(now_ms);

    CHECK(chip.restarts == 1);
    CHECK(chip.factory_resets == 0);
    CHECK(chip.aviation_dynamic_model());
    CHECK(chip.solution_period_ms == parts::L76k::kSolutionPeriodMs);
    CHECK(gnss.config_stage() == parts::L76k::ConfigStage::Ready);

    run(gnss, chip, now_ms + 10, now_ms + 5000);
    CHECK_FALSE(gnss.solution().fix_valid);
    run(gnss, chip, now_ms + 5010, now_ms + models::L76k::kColdStartTtffMs + 3000);
    CHECK(gnss.solution().fix_valid);
}
