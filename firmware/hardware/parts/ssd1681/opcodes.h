#ifndef SKYBLIP_HARDWARE_PARTS_SSD1681_OPCODES_H
#define SKYBLIP_HARDWARE_PARTS_SSD1681_OPCODES_H

#include <cstdint>

namespace skyblip::parts::ssd1681 {

constexpr uint8_t kDriverOutputControl = 0x01;
constexpr uint8_t kGateVoltage = 0x03;
constexpr uint8_t kSourceVoltage = 0x04;
constexpr uint8_t kDeepSleep = 0x10;
constexpr uint8_t kDataEntryMode = 0x11;
constexpr uint8_t kSoftwareReset = 0x12;
constexpr uint8_t kTemperatureSensorControl = 0x18;
constexpr uint8_t kWriteTemperature = 0x1A;
constexpr uint8_t kMasterActivation = 0x20;
constexpr uint8_t kDisplayUpdateControl2 = 0x22;
constexpr uint8_t kWriteRam = 0x24;
constexpr uint8_t kWriteRamPrevious = 0x26;
constexpr uint8_t kWriteVcom = 0x2C;
constexpr uint8_t kWriteLut = 0x32;
constexpr uint8_t kCalculateCrc = 0x34;
constexpr uint8_t kBorderWaveform = 0x3C;
constexpr uint8_t kEndOption = 0x3F;
constexpr uint8_t kSetRamXRange = 0x44;
constexpr uint8_t kSetRamYRange = 0x45;
constexpr uint8_t kSetRamXCounter = 0x4E;
constexpr uint8_t kSetRamYCounter = 0x4F;

constexpr uint8_t kDeepSleepRetainRam = 0x01;
constexpr uint8_t kInternalTemperatureSensor = 0x80;

constexpr uint8_t kSequenceEnablesAnalog = 0x40;
constexpr uint8_t kSequenceDisablesAnalog = 0x02;

constexpr uint8_t kSequenceFull = 0xF7;
constexpr uint8_t kSequencePartial = 0xFF;
constexpr uint8_t kSequencePartialHeld = 0xFC;
constexpr uint8_t kSequenceWipe = 0xFC;
constexpr uint8_t kSequenceLoadMode1 = 0x91;
constexpr uint8_t kSequenceLoadMode2 = 0x99;
constexpr uint8_t kSequenceSenseLoadMode1 = 0xB1;
constexpr uint8_t kSequenceSenseLoadMode2 = 0xB9;
constexpr uint8_t kSequenceRailsOn = 0xC0;
constexpr uint8_t kSequenceRailsOff = 0x03;
constexpr uint8_t kSequencePartialLoadedLut = 0xCF;
constexpr uint8_t kSequenceFullLoadedLut = 0xC7;
constexpr uint8_t kSequencePartialRailsUp = 0x3C;

constexpr uint8_t kBorderFollowLut1 = 0x05;
constexpr uint8_t kBorderVcom = 0x80;

constexpr uint8_t kRamWhite = 0xFF;
constexpr uint8_t kRamBlack = 0x00;

}

#endif
