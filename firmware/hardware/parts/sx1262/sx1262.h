#ifndef SKYBLIP_HARDWARE_PARTS_SX1262_H
#define SKYBLIP_HARDWARE_PARTS_SX1262_H

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "hardware/io/io.h"

namespace skyblip::parts {

enum class RadioMode : uint8_t { Sleep, Standby, Tx, Rx };

enum class RadioEventType : uint8_t { None, RxDone, CrcError, TxDone, Timeout, Fault };

struct RadioEvent {
    RadioEventType type{RadioEventType::None};
    uint8_t bytes{0};
    int8_t rssi_dbm{0};
    bool rssi_valid{false};
};

struct RadioConfig {
    uint32_t frequency_hz{868200000};
    uint32_t bitrate{100000};
    uint32_t deviation_hz{50000};
    uint32_t bandwidth_hz{200000};
    uint16_t gaussian_bt_e2{0};
    const uint8_t* sync{nullptr};
    uint8_t sync_bits{0};
    uint8_t payload_bytes{0};
    const uint8_t* tx_sync{nullptr};
    uint8_t tx_sync_bits{0};
    uint16_t tx_preamble_chips{0};
    int16_t frequency_correction_e1_ppm{0};
};

class Sx1262 {
   public:
    Sx1262(io::Spi& spi, io::Gpio& gpio, io::Delay& delay, int busy_pin, int reset_pin,
           int dio1_pin)
        : spi_(spi),
          gpio_(gpio),
          delay_(delay),
          busy_pin_(busy_pin),
          reset_pin_(reset_pin),
          dio1_pin_(dio1_pin) {}

    enum class ProbeOutcome : uint8_t { Ok, BusyTimeout, SpiError, ReadMismatch };

    struct Probe {
        ProbeOutcome outcome{ProbeOutcome::Ok};
        uint8_t read_back[2]{0, 0};
    };

    Status probe();
    Probe last_probe() const { return last_probe_; }

    Status begin();
    Status configure_radio(const RadioConfig& config);

    Status transmit(const uint8_t* data, uint8_t bytes);
    Status stage_tx(const uint8_t* data, uint8_t bytes);
    Status set_conducted_power(int8_t dbm);
    Status key_tx();
    uint32_t air_us(uint8_t bytes) const;
    Status start_receive();

    void sleep();
    Status wake();

    Result<int8_t> instant_rssi_dbm();

    Status wait_ready() { return wait_busy_low(); }

    RadioEvent poll(uint8_t* out, uint8_t capacity);
    bool irq_asserted() { return gpio_.get(dio1_pin_); }

    bool service(uint32_t elapsed_ms, uint32_t rx_silence_ceiling_ms = 30000);

    RadioMode mode() const { return mode_; }
    uint32_t reinitialisations() const { return reinitialisations_; }
    uint32_t tx_recovery_count() const { return tx_recovery_count_; }
    uint16_t device_errors() const { return device_errors_; }

   private:
    Status wait_busy_low(uint32_t max_spins = 100000);
    void select_when_ready();
    Status command(uint8_t opcode, const uint8_t* parameters, size_t bytes);
    Status read_command(uint8_t opcode, uint8_t* out, size_t bytes);
    Status write_frame(const uint8_t* head, size_t head_bytes, const uint8_t* data, size_t bytes);
    Status read_frame(const uint8_t* head, size_t head_bytes, uint8_t* out, size_t bytes);
    Status transfer(const uint8_t* tx, uint8_t* rx, size_t bytes);
    Status write_register(uint16_t address, const uint8_t* data, size_t bytes);
    Status read_register(uint16_t address, uint8_t* out, size_t bytes);
    Status reset_to_standby();
    Status verify_link();
    Status enter_standby();
    Status enter_standby_on_tcxo();
    Status enter_standby_on(uint8_t clock);
    Status reach_standby_on_tcxo();
    bool holds(const RadioConfig& config) const;
    bool hops_to(const RadioConfig& config) const;
    Status retune(const RadioConfig& config, RadioMode was);
    Status write_frequency(const RadioConfig& config);
    Status configure_modulation(const RadioConfig& config);
    Status configure_rx_gain();
    Status configure_tx_clamp();
    Status configure_tx_modulation();
    Status configure_power();
    Status configure_irq();
    Result<int8_t> packet_rssi_dbm();
    Result<uint8_t> read_payload(uint8_t* out, uint8_t capacity);
    Status check_device_errors();
    Status clear_device_errors();
    Status configure_frame(const RadioConfig& config);
    Status write_packet_parameters(uint8_t payload_bytes, uint16_t preamble_chips,
                                   uint8_t sync_bits);
    uint32_t tx_timeout_ticks(uint8_t bytes) const;
    void recover_tx();
    Status reinitialise();

    static constexpr size_t kWriteFrameBytes = 3 + 255;
    static constexpr size_t kReadFrameBytes = 16;

    io::Spi& spi_;
    io::Gpio& gpio_;
    io::Delay& delay_;
    uint8_t frame_[kWriteFrameBytes]{};
    int busy_pin_, reset_pin_, dio1_pin_;
    RadioMode mode_{RadioMode::Sleep};
    RadioConfig config_{};
    bool brought_up_{false};
    bool configured_{false};
    bool tuned_{false};
    uint8_t packet_bytes_{0};
    bool tx_framing_{false};
    uint8_t staged_bytes_{0};
    uint32_t since_rx_ms_{0};
    uint32_t reinitialisations_{0};
    bool reinitialisation_owed_{false};
    uint32_t tx_recovery_count_{0};
    uint16_t device_errors_{0};
    Probe last_probe_{};
};

namespace sx1262 {
constexpr uint8_t kSetStandby = 0x80;
constexpr uint8_t kStandbyOnRcOscillator = 0x00;
constexpr uint8_t kStandbyOnCrystalOscillator = 0x01;
constexpr uint8_t kSetRxTxFallbackMode = 0x93;
constexpr uint8_t kFallbackFrequencySynthesis = 0x40;
constexpr uint8_t kFallbackStandbyOnCrystalOscillator = 0x30;
constexpr uint8_t kFallbackStandbyOnRcOscillator = 0x20;
constexpr uint8_t kSetRegulatorMode = 0x96;
constexpr uint8_t kRegulatorLdo = 0x00;
constexpr uint8_t kRegulatorDcDc = 0x01;
constexpr uint8_t kSetDio3AsTcxoControl = 0x97;
constexpr uint8_t kSetDio2AsRfSwitch = 0x9D;
constexpr uint8_t kCalibrate = 0x89;
constexpr uint8_t kTcxoVoltage1v8 = 0x02;
constexpr uint8_t kCalibrateImage = 0x98;
constexpr uint8_t kSetTx = 0x83;
constexpr uint8_t kSetRx = 0x82;
constexpr uint8_t kSetRfFrequency = 0x86;
constexpr uint8_t kSetPacketType = 0x8A;
constexpr uint8_t kSetModulationParameters = 0x8B;
constexpr uint8_t kSetPacketParameters = 0x8C;
constexpr uint8_t kSetPaConfig = 0x95;
constexpr uint8_t kSetTxParameters = 0x8E;
constexpr uint8_t kSetDioIrqParameters = 0x08;
constexpr uint8_t kWriteRegister = 0x0D;
constexpr uint8_t kReadRegister = 0x1D;
constexpr uint8_t kSetSleep = 0x84;
constexpr uint8_t kSleepWarmStartNoRtc = 0x04;
constexpr uint8_t kSleepColdStartNoRtc = 0x00;
constexpr uint16_t kSyncWordRegister = 0x06C0;

constexpr uint16_t kRxGainRegister = 0x08AC;
constexpr uint8_t kRxGainPowerSaving = 0x94;
constexpr uint8_t kRxGainBoosted = 0x96;
constexpr uint16_t kRetentionListRegister = 0x029F;
constexpr uint8_t kRetainRxGain[3] = {0x01, static_cast<uint8_t>(kRxGainRegister >> 8),
                                      static_cast<uint8_t>(kRxGainRegister & 0xFF)};
constexpr uint8_t kLinkProbePattern[2] = {0xA5, 0x5A};
constexpr uint8_t kWriteBuffer = 0x0E;
constexpr uint8_t kReadBuffer = 0x1E;
constexpr uint8_t kGetIrqStatus = 0x12;
constexpr uint8_t kClearIrqStatus = 0x02;
constexpr uint8_t kGetStatus = 0xC0;
constexpr uint8_t kGetDeviceErrors = 0x17;
constexpr uint8_t kClearDeviceErrors = 0x07;
constexpr uint16_t kErrorRc64kCalibration = 0x0001;
constexpr uint16_t kErrorRc13mCalibration = 0x0002;
constexpr uint16_t kErrorPllCalibration = 0x0004;
constexpr uint16_t kErrorAdcCalibration = 0x0008;
constexpr uint16_t kErrorImageCalibration = 0x0010;
constexpr uint16_t kErrorCrystalOscillatorStart = 0x0020;
constexpr uint16_t kErrorPllLock = 0x0040;
constexpr uint16_t kErrorPaRamp = 0x0100;
constexpr uint16_t kDeviceErrorMask = 0x01FF;
constexpr uint8_t kGetInstantRssi = 0x15;
constexpr uint8_t kGetRxBufferStatus = 0x13;
constexpr uint8_t kGetPacketStatus = 0x14;
constexpr uint16_t kIrqTxDone = 0x0001;
constexpr uint16_t kIrqRxDone = 0x0002;
constexpr uint16_t kIrqCrcError = 0x0040;
constexpr uint16_t kIrqTimeout = 0x0200;
constexpr uint16_t kIrqMask = kIrqTxDone | kIrqRxDone | kIrqCrcError | kIrqTimeout;

constexpr uint32_t kCrystalHz = 32000000;
constexpr uint8_t kPulseShapeNone = 0x00;
constexpr uint8_t kGaussianBt0p3 = 0x08;
constexpr uint8_t kGaussianBt0p5 = 0x09;
constexpr uint8_t kGaussianBt0p7 = 0x0A;
constexpr uint8_t kGaussianBt1p0 = 0x0B;
constexpr uint8_t kRxBandwidth234kHz = 0x0A;

constexpr uint16_t kTxModulationRegister = 0x0889;
constexpr uint8_t kTxModulationGfskBit = 0x04;

struct RxBandwidthEntry {
    uint32_t bandwidth_hz;
    uint8_t index;
};
constexpr RxBandwidthEntry kRxBandwidths[] = {
    {117300, 0x0B}, {156200, 0x1A}, {187200, 0x12}, {234300, 0x0A},
    {312000, 0x19}, {373600, 0x11}, {467000, 0x09},
};
constexpr int kRxBandwidthCount =
    static_cast<int>(sizeof(kRxBandwidths) / sizeof(kRxBandwidths[0]));

constexpr uint8_t kPaConfigHighPower[4] = {0x04, 0x07, 0x00, 0x01};
constexpr int8_t kPaConfigHighPowerRatedDbm = 22;
constexpr uint8_t kRampTime200Us = 0x04;
// TODO: fc 05sep26 DS 13-21 halves the 90 mA of +14 dBm, once this PA match is measured

constexpr uint16_t kOcpRegister = 0x08E7;
constexpr uint16_t kOcpLimitMa = 120;
constexpr uint8_t kOcpLimitSteps = static_cast<uint8_t>(kOcpLimitMa * 2 / 5);
constexpr uint16_t kOcpRatedPowerLimitMa = 140;
constexpr uint8_t kOcpRatedPowerLimitSteps = static_cast<uint8_t>(kOcpRatedPowerLimitMa * 2 / 5);
constexpr int8_t kConductedFloorDbm = -9;

constexpr uint16_t kTxClampRegister = 0x08D8;
constexpr uint8_t kTxClampWidenBits = 0x1E;
constexpr int8_t kSrd868ErpLimitDbm = 14;

constexpr int16_t kDbiToDbdCentiDb = 215;
constexpr int16_t kAntennaPeakGainDbiCentiDb = 160;
constexpr int16_t kFeedLossCentiDb = 50;
constexpr int8_t kConductedDbm = 14;
constexpr int16_t kResultingErpCentiDb = static_cast<int16_t>(
    kConductedDbm * 100 - kFeedLossCentiDb + kAntennaPeakGainDbiCentiDb - kDbiToDbdCentiDb);
static_assert(kResultingErpCentiDb <= kSrd868ErpLimitDbm * 100,
              "the programmed conducted power exceeds 25 mW e.r.p. with the declared antenna");
constexpr int16_t kAntennaGainCentiDbd =
    static_cast<int16_t>(kAntennaPeakGainDbiCentiDb - kDbiToDbdCentiDb);

constexpr uint8_t kImageBand863to870[2] = {0xD7, 0xDB};

constexpr int16_t kFrequencyTrimCeilingE1Ppm = 100;
constexpr int32_t kFrequencyTrimPerUnit = 10000000;

constexpr uint32_t trimmed_hz(uint32_t frequency_hz, int16_t correction_e1_ppm) {
    int32_t correction = correction_e1_ppm;
    correction =
        std::clamp<int32_t>(correction, -kFrequencyTrimCeilingE1Ppm, kFrequencyTrimCeilingE1Ppm);
    const int64_t offset =
        (static_cast<int64_t>(frequency_hz) * correction) / kFrequencyTrimPerUnit;
    return static_cast<uint32_t>(static_cast<int64_t>(frequency_hz) + offset);
}

constexpr uint32_t kTimeoutStepNs = 15625;
constexpr uint32_t kTimeoutTicksCeiling = 0xFFFFFF;
constexpr uint32_t kTxGuardUs = 25000;

constexpr uint32_t kResetLowUs = 100;
constexpr uint32_t kSleepSettleUs = 500;
constexpr uint16_t kPreambleChips = 16;
constexpr uint8_t kSyncWordBitsCeiling = 64;
constexpr uint8_t kPreambleDetect8Chips = 0x04;
constexpr uint8_t kAddressFilteringOff = 0x00;
constexpr uint8_t kFixedLength = 0x00;
constexpr uint8_t kCrcOff = 0x01;
constexpr uint8_t kCrcOneByte = 0x00;
constexpr uint8_t kWhiteningOff = 0x00;
constexpr uint8_t kReadChunkBytes = 64;
}

}

#endif
