#include "core/protocol/adsl_uplink.h"
#include "core/protocol/air.h"
#include "doctest/doctest.h"
#include "hardware/parts/sx1262/model.h"
#include "hardware/parts/sx1262/sx1262.h"
#include "test/support/sx1262_rig.h"

using namespace skyblip;
using namespace skyblip::parts;

TEST_CASE("sx1262: begin configures the TCXO (DIO3) and RF switch (DIO2) for T-Echo wiring") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    CHECK(radio.begin() == Status::Ok);
    CHECK(chip.saw_command(sx1262::kSetDio2AsRfSwitch));
    CHECK(chip.saw_command(sx1262::kSetDio3AsTcxoControl));
    CHECK(chip.saw_command(sx1262::kCalibrate));
}

TEST_CASE("sx1262: begin puts the part on its DC-DC converter, before it calibrates against it") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    CHECK(chip.saw_command(sx1262::kSetRegulatorMode));
    CHECK(chip.regulator_dcdc);
    CHECK(chip.regulator_mode == sx1262::kRegulatorDcDc);
    CHECK(chip.command_order(sx1262::kSetRegulatorMode) < chip.command_order(sx1262::kCalibrate));
    CHECK(chip.command_order(sx1262::kSetRegulatorMode) <
          chip.command_order(sx1262::kCalibrateImage));
    CHECK(chip.fault == models::Sx1262::Fault::None);
}

TEST_CASE("sx1262: a chip that was never taken off its LDO is not believed") {
    models::Sx1262 chip;
    chip.standby = true;
    const uint8_t rx[4] = {sx1262::kSetRx, 0xFF, 0xFF, 0xFF};
    chip.select(true);
    chip.transfer(rx, nullptr, sizeof(rx));
    chip.select(false);
    CHECK(chip.faults > 0);

    models::Sx1262 restarted;
    Sx1262 radio = driver_for(restarted);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(restarted.regulator_dcdc);
    restarted.set(restarted.reset_pin, false);
    restarted.wait_at_least_us(models::Sx1262::kResetLowFloorUs);
    restarted.set(restarted.reset_pin, true);
    CHECK_FALSE(restarted.regulator_dcdc);
    CHECK(restarted.regulator_mode == sx1262::kRegulatorLdo);
    REQUIRE(radio.begin() == Status::Ok);
    CHECK(restarted.regulator_dcdc);
}

TEST_CASE("sx1262: the receiver runs on the boosted gain, not the reset default") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    CHECK(chip.rx_gain == sx1262::kRxGainBoosted);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    CHECK(chip.rx_gain == sx1262::kRxGainBoosted);
    REQUIRE(radio.start_receive() == Status::Ok);
    CHECK(chip.rx_gain == sx1262::kRxGainBoosted);
}

TEST_CASE("sx1262: the boosted gain survives the warm start the radio sleeps into") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    REQUIRE(chip.rx_gain == sx1262::kRxGainBoosted);

    radio.sleep();
    CHECK(chip.sleeping);
    CHECK(chip.rx_gain == sx1262::kRxGainBoosted);
    REQUIRE(radio.wake() == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    CHECK(chip.rx_gain == sx1262::kRxGainBoosted);

    models::Sx1262 forgetful;
    forgetful.standby = true;
    const uint8_t gain[4] = {sx1262::kWriteRegister, 0x08, 0xAC, sx1262::kRxGainBoosted};
    forgetful.select(true);
    forgetful.transfer(gain, nullptr, sizeof(gain));
    forgetful.select(false);
    REQUIRE(forgetful.rx_gain == sx1262::kRxGainBoosted);
    const uint8_t sleep[2] = {sx1262::kSetSleep, sx1262::kSleepWarmStartNoRtc};
    forgetful.select(true);
    forgetful.transfer(sleep, nullptr, sizeof(sleep));
    forgetful.select(false);
    CHECK(forgetful.rx_gain == sx1262::kRxGainPowerSaving);
}

TEST_CASE("sx1262: a reinitialised radio is on the boosted gain again") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(chip.rx_gain == sx1262::kRxGainBoosted);

    chip.set(chip.reset_pin, false);
    chip.wait_at_least_us(models::Sx1262::kResetLowFloorUs);
    chip.set(chip.reset_pin, true);
    CHECK(chip.rx_gain == sx1262::kRxGainPowerSaving);

    REQUIRE(radio.begin() == Status::Ok);
    CHECK(chip.rx_gain == sx1262::kRxGainBoosted);
    CHECK(chip.fault == models::Sx1262::Fault::None);
}

TEST_CASE("sx1262: begin + configure + receive brings the modem to Rx") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    CHECK(radio.begin() == Status::Ok);
    CHECK(radio.mode() == RadioMode::Standby);
    CHECK(radio.configure_radio(RadioConfig{}) == Status::Ok);
    CHECK(radio.start_receive() == Status::Ok);
    CHECK(radio.mode() == RadioMode::Rx);
    CHECK(chip.reset_pulses >= 1);
}

TEST_CASE("sx1262: a queued RX packet is delivered via poll") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    uint8_t packet[8] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
    chip.queue_rx(packet, 8);
    uint8_t buffer[32];
    RadioEvent event = radio.poll(buffer, sizeof(buffer));
    CHECK(event.type == RadioEventType::RxDone);
    CHECK(int(event.bytes) == 8);
    CHECK(buffer[0] == 0x11);
    CHECK(buffer[7] == 0x88);
}

TEST_CASE("sx1262: a CRC-error RX is reported as CrcError, NOT delivered") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    uint8_t packet[4] = {1, 2, 3, 4};
    chip.queue_rx(packet, 4, true);
    uint8_t buffer[32];
    RadioEvent event = radio.poll(buffer, sizeof(buffer));
    CHECK(event.type == RadioEventType::CrcError);
}

TEST_CASE("sx1262: BUSY stuck high is surfaced as a fault, not a hang") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    chip.busy_stuck = true;
    uint8_t buffer[32];
    RadioEvent event = radio.poll(buffer, sizeof(buffer));
    CHECK(event.type == RadioEventType::Fault);
}

TEST_CASE("sx1262: a configuration that timed out in standby is written again on the next call") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    RadioConfig config{};
    REQUIRE(radio.configure_radio(config) == Status::Ok);
    REQUIRE(radio.mode() == RadioMode::Standby);

    SUBCASE("a new modem") { config.bitrate = 200000; }
    SUBCASE("a new frequency on the same modem") { config.frequency_hz = 868400000; }

    chip.busy_stuck = true;
    REQUIRE(radio.configure_radio(config) == Status::Timeout);
    chip.busy_stuck = false;
    chip.frequency_hz = 0;
    chip.bitrate = 0;

    CHECK(radio.configure_radio(config) == Status::Ok);
    CHECK((chip.frequency_hz + 500) / 1000 == (config.frequency_hz + 500) / 1000);
    CHECK(chip.bitrate == config.bitrate);
}

TEST_CASE(
    "sx1262: health watchdog reinitialises after no-RX timeout (no-RX-in-N reinitialisation, "
    "tested)") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    CHECK(radio.reinitialisations() == 0);
    CHECK_FALSE(radio.service(29000, 30000));
    CHECK(radio.service(2000, 30000));
    CHECK(radio.reinitialisations() == 1);
    CHECK(radio.mode() == RadioMode::Rx);
    uint8_t packet[2] = {0xAB, 0xCD};
    chip.queue_rx(packet, 2);
    uint8_t buffer[8];
    radio.poll(buffer, sizeof(buffer));
    CHECK_FALSE(radio.service(29000, 30000));
}

TEST_CASE("sx1262: a part that wedges outside RX is reset by the no-RX rope") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    RadioConfig next_dwell{};
    next_dwell.frequency_hz = 869525000;

    SUBCASE("after a burst") {
        REQUIRE(radio.start_receive() == Status::Ok);
        const uint8_t frame[4] = {1, 2, 3, 4};
        REQUIRE(radio.transmit(frame, sizeof(frame)) == Status::Ok);
        chip.busy_stuck = true;
        CHECK(radio.start_receive() == Status::Timeout);
        CHECK(radio.configure_radio(next_dwell) == Status::Timeout);
        CHECK(radio.mode() == RadioMode::Tx);
    }
    SUBCASE("in standby, while a dwell is set up") {
        chip.busy_stuck = true;
        CHECK(radio.configure_radio(next_dwell) == Status::Timeout);
        CHECK(radio.mode() == RadioMode::Standby);
    }

    CHECK_FALSE(radio.service(29000, 30000));
    chip.busy_stuck = false;
    CHECK(radio.service(2000, 30000));
    CHECK(radio.reinitialisations() == 1);
    CHECK(radio.mode() == RadioMode::Rx);
}

TEST_CASE("sx1262: a reinitialisation that failed after the reset keys nothing until one succeeds" *
          doctest::test_suite("main")) {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    chip.miso_dead = true;
    REQUIRE(radio.service(31000, 30000));
    chip.miso_dead = false;

    CHECK(radio.configure_radio(RadioConfig{}) == Status::Down);
    const uint8_t frame[4] = {1, 2, 3, 4};
    CHECK(radio.transmit(frame, sizeof(frame)) == Status::Invalid);
    CHECK(radio.start_receive() == Status::Invalid);
    CHECK_FALSE(chip.tx_pending);
    CHECK_FALSE(chip.receiving);

    REQUIRE(radio.service(30000, 30000));
    CHECK(radio.reinitialisations() == 2);
    CHECK(radio.mode() == RadioMode::Rx);
    CHECK(chip.tcxo_on_dio3);
    CHECK(radio.configure_radio(RadioConfig{}) == Status::Ok);
}

TEST_CASE("sx1262: sleep is a warm start with the RTC off, and an NSS edge brings it back") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    radio.sleep();
    CHECK(radio.mode() == RadioMode::Sleep);
    CHECK(chip.sleep_config == sx1262::kSleepWarmStartNoRtc);
    CHECK((chip.sleep_config & 0x05) == 0x04);
    CHECK(radio.wake() == Status::Ok);
    CHECK(radio.start_receive() == Status::Ok);
    CHECK(chip.receiving);
    CHECK(radio.wake() == Status::Ok);
    CHECK(chip.wakes == 1);
}

TEST_CASE("sx1262: a transmission that never completes is recovered to RX and counted") {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    const uint8_t frame[4] = {1, 2, 3, 4};
    REQUIRE(radio.transmit(frame, sizeof(frame)) == Status::Ok);
    REQUIRE(radio.mode() == RadioMode::Tx);
    CHECK(radio.tx_recovery_count() == 0);
    REQUIRE(chip.expire_tx());
    uint8_t buffer[32];
    CHECK(radio.poll(buffer, sizeof(buffer)).type == RadioEventType::Timeout);
    CHECK(radio.tx_recovery_count() == 1);
    CHECK(radio.mode() == RadioMode::Rx);
    CHECK(chip.receiving);
}

TEST_CASE(
    "sx1262: packet RSSI reads RssiSync so trailing silence in a fixed window cannot drag it to "
    "noise" *
    doctest::test_suite("main")) {
    models::Sx1262 chip;
    Sx1262 radio = driver_for(chip);
    REQUIRE(radio.begin() == Status::Ok);
    REQUIRE(radio.configure_radio(RadioConfig{}) == Status::Ok);
    REQUIRE(radio.start_receive() == Status::Ok);
    uint8_t packet[8] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
    chip.queue_rx(packet, 8, false, -84);
    chip.rx_avg_rssi_dbm = -110;
    uint8_t buffer[32];
    const RadioEvent event = radio.poll(buffer, sizeof(buffer));
    CHECK(event.type == RadioEventType::RxDone);
    CHECK(event.rssi_valid);
    CHECK(event.rssi_dbm == -84);
}
