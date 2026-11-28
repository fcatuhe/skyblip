#include "core/protocol/adsl_uplink.h"
#include "core/protocol/air.h"
#include "doctest/doctest.h"
#include "hardware/parts/sx1262/model.h"
#include "hardware/parts/sx1262/sx1262.h"
#include "products/skyblip_go/settings.h"
#include "test/support/sx1262_rig.h"

using namespace skyblip;
using namespace skyblip::parts;

TEST_CASE("sx1262: the tuned channel is what the PLL word resolves back to") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    config.frequency_hz = 868200000;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz > 868199000);
    CHECK(chip.frequency_hz < 868201000);
    config.frequency_hz = 868400000;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz > 868399000);
    CHECK(chip.frequency_hz < 868401000);
}

TEST_CASE("sx1262: carrier sense reads the level on the tuned channel" *
          doctest::test_suite("main")) {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    chip.rssi_dbm = -110;
    CHECK(radio.instant_rssi_dbm().value() == -110);
    chip.rssi_dbm = -48;
    CHECK(radio.instant_rssi_dbm().value() == -48);
}

TEST_CASE("sx1262: an assessment interval is a run of reads, each answering for its own instant") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);

    const int8_t levels[4] = {-112, -112, -44, -112};
    chip.set_rssi_sequence(levels, 4);
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < 4; i++) {
            CAPTURE(pass);
            CAPTURE(i);
            CHECK(radio.instant_rssi_dbm().value() == levels[i]);
        }

    chip.set_rssi_sequence(nullptr, 0);
    chip.rssi_dbm = -97;
    CHECK(radio.instant_rssi_dbm().value() == -97);
    CHECK(radio.instant_rssi_dbm().value() == -97);
}

TEST_CASE("sx1262: a delivered packet carries the level it arrived with") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    uint8_t packet[4] = {1, 2, 3, 4};
    chip.queue_rx(packet, 4, false, -73);
    uint8_t buffer[8];
    const RadioEvent event = radio.poll(buffer, sizeof(buffer));
    CHECK(event.type == RadioEventType::RxDone);
    CHECK(event.rssi_dbm == -73);
}

TEST_CASE("sx1262: the modem is programmed for 100 kbps, 50 kHz deviation, 234.3 kHz, unshaped" *
          doctest::test_suite("main")) {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    config.sync = protocol::kSharedSync;
    config.sync_bits = protocol::kSharedSyncBits;
    config.payload_bytes = protocol::kRxChipBytes;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.modulation_set);
    CHECK(chip.bitrate == 100000);
    CHECK(chip.deviation_hz > 49990);
    CHECK(chip.deviation_hz < 50010);
    CHECK(chip.modulation[3] == sx1262::kPulseShapeNone);
    CHECK(chip.modulation[4] == sx1262::kRxBandwidth234kHz);
    CHECK(chip.pulse_shape == sx1262::kPulseShapeNone);
    CHECK(chip.rx_bandwidth == sx1262::kRxBandwidth234kHz);
    CHECK(chip.command_order(sx1262::kSetRfFrequency) <
          chip.command_order(sx1262::kSetModulationParameters));
    CHECK(chip.command_order(sx1262::kSetModulationParameters) <
          chip.command_order(sx1262::kSetPacketParameters));
}

TEST_CASE("sx1262: the O band is programmed for 200 kbps GMSK in a 250 kHz channel" *
          doctest::test_suite("main")) {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    config.frequency_hz = 869525000;
    config.bitrate = adsl::kUplinkChipRateBps;
    config.deviation_hz = adsl::kUplinkDeviationHz;
    config.bandwidth_hz = adsl::kUplinkChannelBandwidthHz;
    config.gaussian_bt_e2 = adsl::kUplinkGaussianBtE2;
    config.sync = adsl::kUplinkSync;
    config.sync_bits = adsl::kUplinkSyncBits;
    config.payload_bytes = 1 + adsl::kUplinkMaxLength;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.bitrate == 200000);
    CHECK(chip.deviation_hz > 49990);
    CHECK(chip.deviation_hz < 50010);
    CHECK(chip.pulse_shape == sx1262::kGaussianBt0p5);
    CHECK(chip.rx_bandwidth == 0x19);
    CHECK(chip.payload_bytes == 1 + adsl::kUplinkMaxLength);
    CHECK(chip.payload_bytes == 230);
}

TEST_CASE("sx1262: a modem left on its reset defaults frames nothing off the air") {
    models::Sx1262 chip;
    chip.sync_bits = protocol::kSharedSyncBits;
    chip.payload_bytes = protocol::kRxChipBytes;
    for (uint8_t i = 0; i < protocol::kSharedSyncBits / 8; i++)
        chip.sync[i] = protocol::kSharedSync[i];
    uint8_t payload[adsl::kFrameBytes] = {0};
    uint8_t chips[protocol::kTxChipBytes] = {0};
    const size_t chip_bytes =
        wire::manchester_frame(adsl::kSyncWord, payload, sizeof(payload), chips);
    CHECK_FALSE(chip.receive_air(chips, static_cast<uint8_t>(chip_bytes)));
}

TEST_CASE("sx1262: with no frequency trim the PLL word is exactly the channel asked for") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    config.frequency_hz = 868200000;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    const uint32_t untrimmed = chip.frequency_hz;

    config.frequency_correction_e1_ppm = 0;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz == untrimmed);
}

TEST_CASE("sx1262: a frequency trim moves the programmed carrier by its own ppm, both ways") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    config.frequency_hz = 868200000;

    config.frequency_correction_e1_ppm = 100;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz >= 868208680u);
    CHECK(chip.frequency_hz <= 868208682u);

    config.frequency_correction_e1_ppm = -100;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz >= 868191316u);
    CHECK(chip.frequency_hz <= 868191318u);

    config.frequency_hz = 869525000;
    config.frequency_correction_e1_ppm = 100;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz >= 869533693u);
    CHECK(chip.frequency_hz <= 869533695u);
}

TEST_CASE("sx1262: a trim past the band's own limit is clamped, not programmed" *
          doctest::test_suite("main")) {
    CHECK(int(sx1262::kFrequencyTrimCeilingE1Ppm) == int(go::kFrequencyTrimCeilingE1Ppm));

    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    config.frequency_hz = 868200000;
    config.frequency_correction_e1_ppm = sx1262::kFrequencyTrimCeilingE1Ppm;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    const uint32_t at_limit = chip.frequency_hz;

    config.frequency_correction_e1_ppm = 32767;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz == at_limit);
    CHECK(chip.frequency_hz < 868600000u);

    config.frequency_correction_e1_ppm = -32768;
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    CHECK(chip.frequency_hz > 868000000u);
}
