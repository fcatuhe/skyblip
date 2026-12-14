#include <initializer_list>
#include <string>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/protocol/nmea_out.h"
#include "core/timing/slot.h"
#include "core/timing/transmit_gate.h"
#include "core/traffic/alarm.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "simulator/simulator.h"

using namespace skyblip;

namespace {

const char* kInlineScenario =
    "{\"name\":\"inline\",\"mode\":\"training\",\"altitude_m\":900,\"speed_kt\":50,"
    "\"track_deg\":90,\"duration_ms\":6000,"
    "\"aircraft\":[{\"north_m\":600,\"east_m\":200,\"up_m\":30,\"speed_mps\":40,"
    "\"track_deg\":200,\"climb_mps_e1\":-25}],"
    "\"events\":[{\"at_ms\":3000,\"expect_traffic_minimum\":1},"
    "{\"at_ms\":5000,\"expect_alarm_minimum\":1},{\"at_ms\":5500,\"fix\":0}]}";

void replay(simulator::Simulator& simulator) {
    const uint32_t until =
        simulator.scenario().duration_ms == 0 ? 10000 : simulator.scenario().duration_ms;
    simulator.run(until);
}

}

TEST_CASE("scenario: the parser reads own-ship, traffic and events") {
    simulator::Scenario scenario;
    const int bytes = static_cast<int>(__builtin_strlen(kInlineScenario));
    REQUIRE(simulator::parse_scenario(kInlineScenario, bytes, scenario));
    CHECK(scenario.name == "inline");
    CHECK(scenario.mode == simulator::Mode::Training);
    CHECK(scenario.altitude_m == 900);
    CHECK(scenario.track_deg == 90);
    CHECK(scenario.duration_ms == 6000);
    REQUIRE(scenario.aircraft.size() == 1);
    CHECK(scenario.aircraft[0].north_m == doctest::Approx(600));
    CHECK(scenario.aircraft[0].track_deg == doctest::Approx(200));
    CHECK(scenario.aircraft[0].climb_mps == doctest::Approx(-2.5));
    REQUIRE(scenario.events.size() == 3);
    CHECK(scenario.events[0].kind == simulator::EventKind::ExpectTrafficMinimum);
    CHECK(scenario.events[1].kind == simulator::EventKind::ExpectAlarmMinimum);
    CHECK(scenario.events[2].kind == simulator::EventKind::Fix);
    CHECK(scenario.events[2].value == 0);
}

TEST_CASE("scenario: a loaded scenario names the device, and a file can say which name") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);

    simulator::Scenario scenario;
    const int bytes = static_cast<int>(__builtin_strlen(kInlineScenario));
    REQUIRE(simulator::parse_scenario(kInlineScenario, bytes, scenario));
    simulator.load(scenario);
    CHECK(std::string(simulator.product().settings().flown().callsign) == "S-BLIP");

    simulator::Scenario named;
    const char* json = "{\"name\":\"named\",\"callsign\":\"F-CBAY\"}";
    REQUIRE(simulator::parse_scenario(json, static_cast<int>(__builtin_strlen(json)), named));
    simulator.load(named);
    CHECK(std::string(simulator.product().settings().flown().callsign) == "F-CBAY");
}

TEST_CASE("scenario: an empty callsign in the file leaves the device unnamed") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);

    simulator::Scenario scenario;
    const char* json = "{\"name\":\"quiet\",\"callsign\":\"\"}";
    REQUIRE(simulator::parse_scenario(json, static_cast<int>(__builtin_strlen(json)), scenario));
    simulator.load(scenario);
    CHECK(std::string(simulator.product().settings().flown().callsign).empty());
}

TEST_CASE("scenario: an unparseable scenario is refused, not half-applied") {
    simulator::Scenario scenario;
    CHECK_FALSE(simulator::parse_scenario(nullptr, 0, scenario));
    CHECK_FALSE(simulator::load_scenario("scenarios/does-not-exist.json", scenario));
}

TEST_CASE("scenario: a training scenario's expectations hold when replayed") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator::Scenario scenario;
    const int bytes = static_cast<int>(__builtin_strlen(kInlineScenario));
    REQUIRE(simulator::parse_scenario(kInlineScenario, bytes, scenario));
    simulator.load(scenario);
    replay(simulator);

    CHECK(simulator.world().failures() == 0);
    CHECK(simulator.product().state().air.rx_ok > 0);
    CHECK_FALSE(simulator.product().state().own.fix_valid);
}

TEST_CASE("scenario: the committed files replay with their expectations met") {
    for (const char* path : {"scenarios/head_on.json", "scenarios/gnss_loss.json",
                             "scenarios/slot_timing.json", "scenarios/pps_loss.json"}) {
        simulator::Simulator simulator;
        REQUIRE(simulator.setup() == Status::Ok);
        REQUIRE_MESSAGE(simulator.load_file(path), path);
        replay(simulator);
        CHECK_MESSAGE(simulator.world().failures() == 0, path);
        CHECK_MESSAGE(simulator.product().state().traffic.count() >= 1, path);
    }
}

TEST_CASE("scenario: a PPS lost shows NO TX PPS through its holdover until the edge comes back") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/pps_loss.json"));
    simulator.run(45000);
    CHECK(simulator.product().state().transmit.shown() == timing::NoTx::Pps);
    CHECK(timing::in_pps_holdover(simulator.product().state().clock));
    for (uint32_t now_ms = 45005; now_ms <= simulator.scenario().duration_ms;
         now_ms += simulator::Simulator::kStepMs)
        simulator.step(now_ms);
    CHECK(simulator.product().state().transmit.shown() == timing::NoTx::None);
    CHECK(simulator.product().state().transmit.transmits());
    CHECK(simulator.world().failures() == 0);
}

TEST_CASE("scenario: pinned transmit phases land where the dwell map says") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/slot_timing.json"));
    replay(simulator);
    CHECK(simulator.product().state().traffic.count() == 2);
    CHECK(simulator.world().air().deaf() > 0);
    CHECK(simulator.world().air().heard() > 0);
}

TEST_CASE("scenario: a failed expectation is reported, not swallowed") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator::Scenario scenario;
    scenario.duration_ms = 3000;
    scenario.events.push_back(
        simulator::ScenarioEvent{2000, simulator::EventKind::ExpectAlarmMinimum, 3});
    simulator.load(scenario);
    replay(simulator);

    CHECK(simulator.world().failures() == 1);
    REQUIRE(simulator.world().first_failure() != nullptr);
}

TEST_CASE("scenario: ADS-L and ALP-TAS traffic are both heard in the same dwells" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/mixed_traffic.json"));
    replay(simulator);

    CHECK(simulator.world().failures() == 0);
    const traffic::TrafficTable& table = simulator.product().state().traffic;
    int adsl = 0, alptas = 0;
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* target = table.at(i);
        if (target == nullptr || !target->used) continue;
        if (target->observation.source == model::Source::AdslDirect) adsl++;
        if (target->observation.source == model::Source::Alptas) alptas++;
    }
    CHECK(adsl == 1);
    CHECK(alptas == 1);
}

TEST_CASE("scenario: the Go names the FLARM aboard and proposes it, not the one across the grid") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/own_flarm.json"));
    const simulator::ScenarioAircraft& aboard = simulator.scenario().aircraft.front();
    simulator.run(25000);
    CHECK(simulator.world().failures() == 0);
    const bus::State& state = simulator.product().state();
    REQUIRE(state.flight.confirmed_state == flight::FlightState::Ground);
    REQUIRE(state.aboard.has_value());
    CHECK(state.aboard->address == aboard.address);
    CHECK(state.aboard->address_mapping_table == adsl::kAddressTableFlarm);
    CHECK(simulator.product().screen().noticing());
    CHECK(simulator.product().screen().notice() == go::ScreenService::Notice::NewFlarm);
}

TEST_CASE("scenario: an ALP-TAS target decodes to where it actually is") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/mixed_traffic.json"));
    simulator.run(5000);

    const traffic::TrafficTable& table = simulator.product().state().traffic;
    const model::Ownship& own = simulator.product().state().own;
    int found = 0;
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* target = table.at(i);
        if (target == nullptr || !target->used ||
            target->observation.source != model::Source::Alptas)
            continue;
        found++;
        const int64_t north_1e7 = target->observation.latitude_1e7 - own.latitude_1e7;
        const int32_t north_m = static_cast<int32_t>((north_1e7 * 11132) / 1000000);
        CHECK(north_m > 400);
        CHECK(north_m < 1100);
        CHECK(target->observation.altitude_m < to_metres(Millimetres(own.altitude_hae_mm)).value);
        CHECK(protocol::address_mapping_table_to_id_type(
                  target->observation.address_mapping_table) == 2);
        CHECK(target->observation.position_valid);
    }
    CHECK(found == 1);
}

TEST_CASE("scenario: a gaggle in one thermal is traffic, not three collisions" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/gaggle.json"));
    replay(simulator);

    CHECK(simulator.world().failures() == 0);
    const traffic::TrafficTable& table = simulator.product().state().traffic;
    CHECK(table.count() == 3);
    CHECK(simulator.product().state().alarm_level == traffic::Level::None);
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* target = table.at(i);
        if (target == nullptr || !target->used) continue;
        CHECK(target->alarm_level == traffic::Level::None);
    }
}

namespace {

struct Encounter {
    static constexpr uint32_t kSampleMs = 100;
    static constexpr uint32_t kSettledMs = 5000;
    static constexpr uint32_t kQuietFromMs = kSettledMs + traffic::kRenotifyFloorMs;

    bool announced{false};
    uint32_t first_ms{0};
    int32_t first_range_m{0};
    int32_t first_true_separation_m{0};
    uint32_t last_spoken_ms{0};
    int beeps_before_settle{0};
    int beeps_after_settle{0};
    int32_t min_true_separation_m{999999};
    uint32_t min_true_separation_ms{0};
    uint8_t level_at_min_true_separation{0};
    int32_t min_reported_m{999999};
    int32_t mean_range_error_m{0};
    int32_t traffic_count{0};
};

const traffic::Target* only_target(const bus::State& state) {
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* target = state.traffic.at(i);
        if (target != nullptr && target->used) return target;
    }
    return nullptr;
}

Encounter measure(simulator::Simulator& simulator) {
    Encounter encounter{};
    const uint32_t until = simulator.scenario().duration_ms;
    int64_t error_sum = 0;
    int samples = 0;
    uint8_t spoken = 0;
    for (uint32_t now_ms = 0; now_ms <= until; now_ms += simulator::Simulator::kStepMs) {
        simulator.step(now_ms);

        if (simulator.buzzer_level() != spoken) {
            spoken = simulator.buzzer_level();
            if (spoken != 0) {
                encounter.last_spoken_ms = now_ms;
                ++(now_ms >= Encounter::kQuietFromMs ? encounter.beeps_after_settle
                                                     : encounter.beeps_before_settle);
            }
        }

        if (now_ms % Encounter::kSampleMs != 0) continue;

        const bus::State& state = simulator.product().state();
        const traffic::Target* target = only_target(state);
        if (target == nullptr) continue;

        const traffic::AlarmAssessment assessment =
            traffic::assess(state.own, target->observation, now_ms);
        if (!assessment.valid) continue;
        const uint8_t level = traffic::to_number(state.alarm_level);
        const int32_t range_m = assessment.relative_distance_m;
        const int32_t true_separation_m = static_cast<int32_t>(simulator.world().separation_m(0));

        if (level >= 1 && !encounter.announced) {
            encounter.announced = true;
            encounter.first_ms = now_ms;
            encounter.first_range_m = range_m;
            encounter.first_true_separation_m = true_separation_m;
        }
        if (range_m < encounter.min_reported_m) encounter.min_reported_m = range_m;
        error_sum +=
            range_m > true_separation_m ? range_m - true_separation_m : true_separation_m - range_m;
        samples++;
        if (true_separation_m < encounter.min_true_separation_m) {
            encounter.min_true_separation_m = true_separation_m;
            encounter.min_true_separation_ms = now_ms;
            encounter.level_at_min_true_separation = level;
        }
        encounter.traffic_count = state.traffic.count();
    }
    if (samples > 0) encounter.mean_range_error_m = static_cast<int32_t>(error_sum / samples);
    return encounter;
}

void report(const Encounter& encounter) {
    MESSAGE("first advisory: t=" << encounter.first_ms
                                 << " ms, model range=" << encounter.first_range_m
                                 << " m, true separation=" << encounter.first_true_separation_m
                                 << " m");
    MESSAGE("beeps: " << encounter.beeps_before_settle << " before " << Encounter::kQuietFromMs
                      << " ms, " << encounter.beeps_after_settle
                      << " after; last at t=" << encounter.last_spoken_ms << " ms");
    MESSAGE("closest approach: " << encounter.min_true_separation_m << " m true at t="
                                 << encounter.min_true_separation_ms << " ms, published level "
                                 << static_cast<int>(encounter.level_at_min_true_separation)
                                 << ", closest the model ever saw " << encounter.min_reported_m
                                 << " m");
    MESSAGE("mean range error: " << encounter.mean_range_error_m << " m");
}

}

TEST_CASE("scenario: two gliders sharing a thermal core are warned about the 15 m pass") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/circling_gaggle.json"));
    const Encounter encounter = measure(simulator);
    report(encounter);

    CHECK(simulator.world().failures() == 0);
    CHECK(encounter.traffic_count == 1);

    CHECK(encounter.min_true_separation_m < 15);
    CHECK(encounter.min_true_separation_ms > 10000);
    CHECK(encounter.announced);
    CHECK(encounter.first_ms < encounter.min_true_separation_ms);

    CHECK(encounter.min_reported_m < 60);
    CHECK(encounter.mean_range_error_m < 20);
}

TEST_CASE("scenario: a glider joining the thermal on a straight line is still caught" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/thermal_joiner.json"));
    const Encounter encounter = measure(simulator);
    report(encounter);

    CHECK(simulator.world().failures() == 0);
    CHECK(encounter.traffic_count == 1);

    CHECK(encounter.announced);
    CHECK(encounter.first_range_m <= traffic::kAdvisoryDistanceM);
    CHECK(encounter.first_range_m > 1800);
    CHECK(encounter.first_ms < 5000);
    CHECK(encounter.min_true_separation_ms - encounter.first_ms > 30000);

    CHECK(encounter.beeps_before_settle == 2);
    CHECK(encounter.beeps_after_settle == 0);

    CHECK(encounter.mean_range_error_m < 40);
}

TEST_CASE("scenario: a takeoff and a landing bracket one flight log session") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/takeoff_and_landing.json"));

    uint32_t parked_records = 0;
    uint32_t parked_writes = 0;
    uint32_t airborne_records = 0;
    bool was_recording = false;
    for (uint32_t now_ms = 0; now_ms <= 130000; now_ms += simulator::Simulator::kStepMs) {
        simulator.step(now_ms);
        if (now_ms == 18000) {
            parked_records = simulator.product().flight_log().records_written();
            parked_writes = simulator.platform().log_flash().writes;
        }
        if (now_ms == 70000) {
            was_recording = simulator.product().flight_log().recording();
            airborne_records = simulator.product().flight_log().records_written();
        }
    }

    CHECK(parked_records == 0);
    CHECK(parked_writes == 0);
    CHECK(was_recording);
    CHECK(airborne_records > 0);

    CHECK(simulator.world().failures() == 0);
    CHECK_FALSE(simulator.product().flight_log().recording());
    CHECK(simulator.product().flight_log().records_written() > airborne_records);
    CHECK(simulator.product().flight_log().sessions_on_flash() == 1);
}

TEST_CASE("scenario: a skyPost relay puts aircraft on the radar that we cannot hear") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    REQUIRE(simulator.load_file("scenarios/ground_relay.json"));
    replay(simulator);

    CHECK(simulator.world().failures() == 0);
    const bus::State& state = simulator.product().state();

    int direct = 0, relayed = 0;
    for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
        const traffic::Target* target = state.traffic.at(i);
        if (target == nullptr || !target->used) continue;
        if (target->observation.source == model::Source::AdslDirect) direct++;
        if (target->observation.source == model::Source::AdslUplink) relayed++;
    }
    CHECK(direct == 1);
    CHECK(relayed == 3);

    CHECK(state.air.uplink_frames > 5);
    CHECK(state.air.uplink_bad == 0);
    CHECK(state.air.uplink_targets + state.air.uplink_stale == 3 * state.air.uplink_frames);
    CHECK(state.air.uplink_stale <= 3);
    CHECK(state.air.rx_ok > 0);

    bool saw_uplink_line = false;
    for (int i = 0; i < simulator.world().air().record_count(); i++) {
        char line[128];
        simulator.world().air().format(i, line, sizeof(line));
        if (std::string(line).find("869.525 RX  ") != std::string::npos &&
            std::string(line).find("UPLINK 3 aircraft") != std::string::npos)
            saw_uplink_line = true;
    }
    CHECK(saw_uplink_line);
}
