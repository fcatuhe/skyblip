#ifndef SKYBLIP_HARDWARE_MODEL_AG3335_H
#define SKYBLIP_HARDWARE_MODEL_AG3335_H

#include <string>

#include "core/gnss/nmea.h"
#include "hardware/io/io.h"
#include "hardware/parts/ag3335/pair.h"
#include "hardware/parts/gnss_truth.h"

namespace skyblip::models {

class Ag3335 : public GnssModel {
   public:
    Ag3335() : GnssModel(14, 70, 110, 130) {}

    static constexpr int kSentenceTypes = 7;
    static constexpr int kGga = 0;
    static constexpr int kGll = 1;
    static constexpr int kGsa = 2;
    static constexpr int kGsv = 3;
    static constexpr int kRmc = 4;
    static constexpr int kVtg = 5;
    static constexpr int kZda = 6;

    static constexpr uint8_t kGps = 1u << 0;
    static constexpr uint8_t kGlonass = 1u << 1;
    static constexpr uint8_t kGalileo = 1u << 2;
    static constexpr uint8_t kBeidou = 1u << 3;
    static constexpr uint8_t kQzss = 1u << 4;
    static constexpr uint8_t kNavic = 1u << 5;

    static constexpr int kPpsUnstated = -1;

    uint8_t satellites_in_view{22};

    bool answers{true};
    uint32_t acks_to_drop{0};
    uint16_t unsupported_command{0};
    uint16_t processing_command{0};
    uint32_t processing_ms{0};
    uint32_t restart_ms{0};

    const char* project_version{"AG3335M_V3.3.0"};
    char frequency{'D'};
    bool band_switch{true};
    bool dual_band{true};

    uint8_t sentence_every[kSentenceTypes]{1, 1, 1, 1, 1, 1, 1};
    uint8_t navigation_mode{1};
    uint8_t nmea_mode{1};
    uint8_t dgps_mode{2};
    bool sbas_enabled{true};
    bool sleep_locked{false};
    int pps_type{kPpsUnstated};
    uint16_t pps_width_ms{0};

    bool sentence_on(int type) const { return sentence_every[type] != 0; }
    bool tracks_l5() const {
        const uint8_t l5 = kGps | kGalileo | kBeidou;
        return frequency == 'D' && dual_band && (constellations & l5) == l5 &&
               (constellations & kNavic) == 0;
    }

    size_t write(const uint8_t* data, size_t bytes) override {
        for (size_t i = 0; i < bytes; i++)
            feed_command_byte(static_cast<char>(data[i]), [this] { take_command(); });
        return bytes;
    }

    void tick(uint32_t now_ms) {
        last_tick_ms_ = now_ms;
        if (!armed_) {
            armed_ = true;
            last_ms_ = now_ms;
            report_ms_ = now_ms;
            return;
        }
        const int32_t elapsed_ms = static_cast<int32_t>(now_ms - last_ms_);
        if (elapsed_ms <= 0) return;
        last_ms_ = now_ms;
        fly(elapsed_ms);
        finish_processing();
        if (restarting()) {
            report_ms_ = now_ms;
            return;
        }
        if (now_ms - report_ms_ < solution_period_ms) return;
        report_ms_ = now_ms;
        emit_burst();
    }

   private:
    static constexpr int kTypeBytes = 7;
    static constexpr int kArgumentsAt = 9;

    uint32_t restart_since_ms_{0};
    bool restarting_{false};
    uint16_t processing_id_{0};
    uint32_t processing_since_ms_{0};
    parts::PairResult processing_result_{parts::PairResult::Success};
    uint32_t report_ms_{0};

    static int next_field(const char* text, int at) {
        while (text[at] != 0 && text[at] != ',' && text[at] != '*') at++;
        return text[at] == ',' ? at + 1 : -1;
    }

    bool restarting() const {
        return restarting_ && last_tick_ms_ - restart_since_ms_ < restart_ms;
    }

    void take_command() {
        if (!answers || restarting()) return;
        commands_seen++;
        const uint16_t id = parts::pair_command_id(command_);
        if (id == 0) return;
        heard_.append(command_ + 1, kTypeBytes);
        heard_ += ',';
        if (!gnss::nmea_checksum_ok(command_, command_length_)) {
            commands_rejected++;
            acknowledge(id, parts::PairResult::ParameterError);
            return;
        }
        if (id == unsupported_command) {
            acknowledge(id, parts::PairResult::Unsupported);
            return;
        }
        const parts::PairResult result = apply(id, command_ + kArgumentsAt);
        if (id != processing_command) {
            acknowledge(id, result);
            return;
        }
        acknowledge(id, parts::PairResult::Processing);
        processing_id_ = id;
        processing_since_ms_ = last_tick_ms_;
        processing_result_ = result;
    }

    parts::PairResult apply(uint16_t id, const char* arguments);
    void apply_constellations(const char* arguments);
    parts::PairResult apply_sentence_rate(const char* arguments);
    void restart(int kind);
    void acknowledge(uint16_t id, parts::PairResult result);
    void finish_processing() {
        if (processing_id_ == 0 || last_tick_ms_ - processing_since_ms_ < processing_ms) return;
        acknowledge(processing_id_, processing_result_);
        processing_id_ = 0;
    }
    void emit_setting();
    void emit_dual_band();
    void emit_burst();
    void emit_gsa();
    void emit_zda();
};

}

#include "hardware/parts/ag3335/model_sentences.h"

#endif
