#ifndef SKYBLIP_HARDWARE_PARTS_AG3335_PAIR_H
#define SKYBLIP_HARDWARE_PARTS_AG3335_PAIR_H

#include <cstdint>

namespace skyblip::parts {

enum class PairResult : uint8_t {
    Success = 0,
    Processing = 1,
    SendFailed = 2,
    Unsupported = 3,
    ParameterError = 4,
    Busy = 5,
};

uint16_t pair_command_id(const char* sentence);

class PairReader {
   public:
    enum class Heard : uint8_t { Nothing, Ack, Setting, DualBand };

    Heard feed(char character);

    uint16_t ack_command() const { return ack_command_; }
    PairResult ack_result() const { return ack_result_; }

    const char* firmware_version() const { return firmware_version_; }
    bool identified() const { return firmware_version_[0] != 0; }
    char frequency() const { return frequency_; }
    bool dual_band_on() const { return dual_band_on_; }

   private:
    static constexpr int kLineBytes = 256;
    static constexpr int kVersionBytes = 32;

    Heard parse(int bytes);
    Heard parse_ack(const char* fields);
    Heard parse_setting(const char* fields);
    Heard parse_dual_band(const char* fields);

    char line_[kLineBytes]{};
    int line_bytes_{0};
    char firmware_version_[kVersionBytes]{};
    char frequency_{0};
    bool dual_band_on_{false};
    uint16_t ack_command_{0};
    PairResult ack_result_{PairResult::Success};
};

}

#endif
