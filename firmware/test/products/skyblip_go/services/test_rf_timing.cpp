#include <cstring>
#include <string>

#include "core/events/rf.h"
#include "core/gnss/first_fix.h"
#include "core/model/aircraft.h"
#include "core/model/band.h"
#include "core/protocol/air.h"
#include "core/radio/log.h"
#include "core/timing/slot.h"
#include "core/timing/slot_timing_statistics.h"
#include "core/timing/transmit.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "hardware/parts/sx1262/model.h"
#include "hardware/parts/sx1262/sx1262.h"
#include "products/skyblip_go/settings.h"
#include "protocols/common/test/channel.h"
#include "simulator/simulator.h"
#include "test/support/simulator_run.h"

using namespace skyblip;

namespace {

void listen_at(simulator::Simulator& simulator, int phase_ms, int slot) {
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_pps_locked(false);
    simulator.world().add_aircraft(800, 0, 0, 30, 180, phase_ms, slot);
}

struct Peer {
    models::Sx1262 chip;
    parts::Sx1262 radio{chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.dio1_pin};

    Peer() {
        REQUIRE(radio.begin() == Status::Ok);
        parts::RadioConfig config{};
        config.sync = protocol::kSharedSync;
        config.sync_bits = protocol::kSharedSyncBits;
        config.payload_bytes = protocol::kRxChipBytes;
        config.bitrate = adsl::kMBandChipRateBps;
        config.deviation_hz = adsl::kMBandDeviationHz;
        config.bandwidth_hz = adsl::kMBandChannelBandwidthHz;
        REQUIRE(radio.configure_radio(config) == Status::Ok);
        REQUIRE(radio.start_receive() == Status::Ok);
    }

    bool frames(const simulator::AirRecord& burst, protocol::Frame& out) {
        if (!chip.receive_air(burst.chips, burst.bytes, false, burst.rssi_dbm, burst.chip_rate_bps))
            return false;
        uint8_t buffer[events::kRfEventBytes];
        const parts::RadioEvent event = radio.poll(buffer, sizeof(buffer));
        REQUIRE(radio.start_receive() == Status::Ok);
        if (event.type != parts::RadioEventType::RxDone) return false;
        return protocol::receive_m_band(buffer, event.bytes, out);
    }
};

}

TEST_CASE("rf: a window the band's own noise walked through is counted, never put on the tape") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_pps_locked(false);
    const uint32_t start = past_settling(simulator);
    run_on(simulator, start, 1000);

    uint8_t burst[protocol::kSyncWindowChipBytes + protocol::kRxChipBytes];
    std::memcpy(burst, protocol::kSharedSync, protocol::kSyncWindowChipBytes);
    wire::RfChannel noise(0xC0FFEE);
    for (size_t i = protocol::kSyncWindowChipBytes; i < sizeof(burst); i++)
        burst[i] = static_cast<uint8_t>(noise.next());

    const int rows_before = simulator.product().state().radio_log.count();
    const uint32_t bad_before = simulator.product().state().air.rx_bad;
    const uint32_t at_ms = start + 2000 + timing::kWindowAMs.start_ms + 150;
    simulator.step(at_ms);
    REQUIRE(simulator.platform().chips().radio.receive_air(burst, sizeof(burst), false, -112,
                                                           adsl::kMBandChipRateBps));
    run_on(simulator, at_ms, 200);

    CHECK(simulator.product().state().air.rx_noise == 1);
    CHECK(simulator.product().state().air.rx_bad == bad_before);
    CHECK(simulator.product().state().radio_log.count() == rows_before);
}

TEST_CASE("rf: what happened on air reaches the station log, sent and heard alike") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(50);
    simulator.world().add_aircraft(1200, 300, 50, 30, 90, 600, 0);
    run_on(simulator, past_settling(simulator), 6000);

    const radio::Log& log = simulator.product().state().radio_log;
    REQUIRE(log.count() > 0);
    bool sent = false, heard = false;
    for (int i = 0; i < log.count(); i++) {
        const radio::Entry& entry = log.newest(i);
        if (entry.verdict == radio::Verdict::Transmitted) sent = true;
        if (entry.verdict != radio::Verdict::Received) continue;
        heard = true;
        CHECK(entry.address != 0);
        CHECK(entry.source == model::Source::AdslDirect);
        CHECK(entry.rssi_valid);
        CHECK(entry.utc_dated);
    }
    CHECK(sent);
    CHECK(heard);
}

TEST_CASE("rf: the log dates a burst to the millisecond of the second it landed in") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(50);
    simulator.world().add_aircraft(1200, 300, 50, 30, 90, 600, 0);
    run_on(simulator, past_settling(simulator), 6000);

    const radio::Log& log = simulator.product().state().radio_log;
    int dated = 0, channelled = 0;
    for (int i = 0; i < log.count(); i++) {
        const radio::Entry& entry = log.newest(i);
        REQUIRE(entry.phase_valid);
        CHECK(entry.into_ms < 1000);
        const bool own = entry.verdict == radio::Verdict::Transmitted;
        const int ended_ms = own && entry.into_ms < simulator::Simulator::kStepMs
                                 ? entry.into_ms + 1000
                                 : entry.into_ms;
        if (entry.band == model::Band::M && ended_ms < timing::kWindowAMs.end_ms - 100) {
            CHECK(entry.channel == 0);
            channelled++;
        }
        if (!own) continue;
        dated++;
        CHECK(ended_ms >= adsl::kDirectStartMs);
        CHECK(ended_ms <= adsl::kDirectEndMs);
        CHECK(entry.tx_span_valid);
        CHECK(entry.tx_span_us > 0);
    }
    CHECK(dated > 0);
    CHECK(channelled > 0);
}

TEST_CASE("rf: a burst own-ship put on air is one another skyBlip frames" *
          doctest::test_suite("main")) {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(50);
    run_on(simulator, past_settling(simulator), 6000);

    const simulator::Air& air = simulator.world().air();
    Peer peer;
    int framed = 0;
    for (int i = 0; i < air.record_count(); i++) {
        const simulator::AirRecord& mine = air.record_at(i);
        if (mine.event != simulator::AirEvent::Tx) continue;
        protocol::Frame heard{};
        REQUIRE(peer.frames(mine, heard));
        CHECK(heard.system == protocol::System::AdslDirect);
        adsl::Packet packet{};
        packet.reset();
        std::memcpy(packet.data, heard.data, heard.bytes);
        REQUIRE(packet.crc_ok(heard.bytes));
        packet.descramble(heard.bytes);
        CHECK(packet.address() == settings::address_of(platform::host::Identity::kSerial));
        framed++;
    }
    CHECK(framed > 0);
}

TEST_CASE("rf: a paraglider below the flight speed transmits every second, flight undefined" *
          doctest::test_suite("main")) {
    for (const uint8_t type : {uint8_t{7}, uint8_t{1}}) {
        CAPTURE(int(type));
        simulator::Simulator simulator;
        REQUIRE(simulator.setup() == Status::Ok);
        simulator.product().settings().flown().aircraft_type = type;
        simulator.world().set_fix(true);
        simulator.world().set_speed_kt(15);
        run_on(simulator, past_settling(simulator), 20000);

        const simulator::Air& air = simulator.world().air();
        Peer peer;
        int positions = 0;
        for (int i = 0; i < air.record_count(); i++) {
            const simulator::AirRecord& mine = air.record_at(i);
            if (mine.event != simulator::AirEvent::Tx) continue;
            protocol::Frame heard{};
            REQUIRE(peer.frames(mine, heard));
            adsl::Packet packet{};
            packet.reset();
            std::memcpy(packet.data, heard.data, heard.bytes);
            packet.descramble(heard.bytes);
            if (!packet.is_position()) continue;
            positions++;
            CHECK(packet.flight_state == (type == 7 ? 0 : 1));
        }
        if (type == 7)
            CHECK(positions >= 19);
        else
            CHECK(positions <= 3);
    }
}

TEST_CASE("rf: a burst is heard only inside the dwell that owns its channel") {
    struct Case {
        int phase_ms;
        int slot;
        bool heard;
    };
    const Case cases[] = {
        {50, 0, false},  {150, 0, false}, {300, 0, false}, {390, 0, false}, {430, 0, false},
        {450, 0, true},  {470, 0, true},  {600, 0, true},  {780, 0, true},  {815, 0, true},
        {835, 1, true},  {900, 1, true},  {990, 1, true},  {100, 1, true},  {190, 1, true},
        {900, 0, false}, {600, 1, false},
    };
    for (const Case& example : cases) {
        simulator::Simulator simulator;
        listen_at(simulator, example.phase_ms, example.slot);
        simulator.run(4000);
        const int heard = count_of(simulator.world().air(), simulator::AirEvent::Rx);
        const int deaf = count_of(simulator.world().air(), simulator::AirEvent::Deaf);
        CAPTURE(example.phase_ms);
        CAPTURE(example.slot);
        CHECK((heard > 0) == example.heard);
        CHECK((deaf > 0) == !example.heard);
        CHECK((simulator.product().state().air.rx_ok > 0u) == example.heard);
    }
}

TEST_CASE("rf: a burst that straddles the second is dated by when it started") {
    simulator::Simulator simulator;
    listen_at(simulator, 995, 1);
    simulator.run(4000);
    const simulator::Air& air = simulator.world().air();
    REQUIRE(air.record_count() > 0);
    for (int i = 0; i < air.record_count(); i++) CHECK(air.record_at(i).phase_ms == 995);
}

TEST_CASE("rf: a heard burst is the frame that was on air, decoded by the real path") {
    simulator::Simulator simulator;
    listen_at(simulator, 600, 0);
    simulator.run(3000);
    REQUIRE(simulator.product().state().air.rx_ok > 0);
    REQUIRE(simulator.product().state().traffic.count() == 1);
    char line[160];
    REQUIRE(simulator.world().air().format(0, line, sizeof(line)) > 0);
    CHECK(std::string(line).find("300001") != std::string::npos);
    CHECK(std::string(line).find("crc ok") != std::string::npos);
    CHECK(std::string(line).find("868.200") != std::string::npos);
}

TEST_CASE("rf: nothing own-ship transmits is a frame own-ship received") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_speed_kt(50);
    simulator.world().add_aircraft(1200, 300, 50, 30, 90, 600, 0);
    run_on(simulator, past_settling(simulator), 6000);

    const simulator::Air& air = simulator.world().air();
    int received = 0, transmitted = 0;
    for (int i = 0; i < air.record_count(); i++) {
        const simulator::AirRecord& mine = air.record_at(i);
        if (mine.event != simulator::AirEvent::Tx) continue;
        transmitted++;
        protocol::Frame sent{};
        REQUIRE(simulator::Air::framed(mine, sent));
        adsl::Packet packet{};
        packet.reset();
        std::memcpy(packet.data, sent.data, sent.bytes);
        REQUIRE(packet.crc_ok(sent.bytes));
        packet.descramble(sent.bytes);
        CHECK(packet.address() == settings::address_of(platform::host::Identity::kSerial));

        for (int j = 0; j < air.record_count(); j++) {
            const simulator::AirRecord& heard = air.record_at(j);
            if (heard.event != simulator::AirEvent::Rx) continue;
            const bool identical =
                heard.bytes == mine.bytes && std::memcmp(heard.chips, mine.chips, mine.bytes) == 0;
            CHECK_FALSE(identical);
        }
    }
    for (int i = 0; i < air.record_count(); i++)
        if (air.record_at(i).event == simulator::AirEvent::Rx) received++;
    CHECK(received > 0);
    CHECK(transmitted > 0);
    CHECK(simulator.product().state().air.rx_ok > 0);
    CHECK(simulator.product().state().air.tx_ok > 0);
}

TEST_CASE("rf: a decoded burst claiming an impossible range never reaches the radar") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_pps_locked(false);
    simulator.world().add_aircraft(120000, 0, 0, 30, 180, 600, 0);
    simulator.run(4000);

    CHECK(simulator.product().state().air.rx_ok > 0);
    CHECK(simulator.product().state().air.rx_bad == 0);
    CHECK(simulator.product().state().traffic.count() == 0);
    CHECK(simulator.product().state().traffic.implausible() > 0);
    CHECK(simulator.product().state().alarm_level == traffic::Level::None);
}

TEST_CASE("rf: a burst from a range the link budget allows is traffic as before") {
    simulator::Simulator simulator;
    REQUIRE(simulator.setup() == Status::Ok);
    simulator.world().set_fix(true);
    simulator.world().set_pps_locked(false);
    simulator.world().add_aircraft(8000, 0, 0, 30, 180, 600, 0);
    simulator.run(4000);

    CHECK(simulator.product().state().air.rx_ok > 0);
    CHECK(simulator.product().state().traffic.count() == 1);
    CHECK(simulator.product().state().traffic.implausible() == 0);
}
