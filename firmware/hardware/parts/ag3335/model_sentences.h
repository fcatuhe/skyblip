#ifndef SKYBLIP_HARDWARE_MODEL_AG3335_SENTENCES_H
#define SKYBLIP_HARDWARE_MODEL_AG3335_SENTENCES_H

#include <algorithm>

#include "core/protocol/nmea_out.h"
#include "core/util/format.h"
#include "hardware/parts/ag3335/model.h"

namespace skyblip::models {

inline parts::PairResult Ag3335::apply(uint16_t id, const char* arguments) {
    switch (id) {
        case 21: return parts::PairResult::Success;
        case 105: return band_switch ? parts::PairResult::Success : parts::PairResult::Unsupported;
        case 382: sleep_locked = argument(arguments, 0) == 1; return parts::PairResult::Success;
        case 66: apply_constellations(arguments); return parts::PairResult::Success;
        case 100:
            nmea_mode = static_cast<uint8_t>(argument(arguments, 0));
            return parts::PairResult::Success;
        case 62: return apply_sentence_rate(arguments);
        case 50: {
            const uint32_t period_ms = argument(arguments, 0);
            if (period_ms < 100 || period_ms > 1000) return parts::PairResult::ParameterError;
            solution_period_ms = period_ms;
            return parts::PairResult::Success;
        }
        case 80:
            navigation_mode = static_cast<uint8_t>(argument(arguments, 0));
            return parts::PairResult::Success;
        case 400:
            dgps_mode = static_cast<uint8_t>(argument(arguments, 0));
            return parts::PairResult::Success;
        case 410: sbas_enabled = argument(arguments, 0) == 1; return parts::PairResult::Success;
        case 752: {
            pps_type = static_cast<int>(argument(arguments, 0));
            const int width_at = next_field(arguments, 0);
            pps_width_ms = width_at < 0 ? 0 : static_cast<uint16_t>(argument(arguments, width_at));
            return parts::PairResult::Success;
        }
        case 4:
        case 5:
        case 6:
        case 7: restart(id - 4); return parts::PairResult::Success;
        default: return parts::PairResult::Unsupported;
    }
}

inline void Ag3335::apply_constellations(const char* arguments) {
    uint8_t enabled = 0;
    int at = 0;
    for (int field = 0; field < 6 && at >= 0; field++) {
        if (argument(arguments, at) == 1) enabled = static_cast<uint8_t>(enabled | (1u << field));
        at = next_field(arguments, at);
    }
    constellations = enabled;
    restart_since_ms_ = last_tick_ms_;
    restarting_ = true;
}

inline parts::PairResult Ag3335::apply_sentence_rate(const char* arguments) {
    const int rate_at = next_field(arguments, 0);
    if (arguments[0] < '0' || arguments[0] > '9' || rate_at < 0)
        return parts::PairResult::ParameterError;
    const uint32_t type = argument(arguments, 0);
    const uint32_t every = argument(arguments, rate_at);
    if (type >= kSentenceTypes || every > 5) return parts::PairResult::ParameterError;
    sentence_every[type] = static_cast<uint8_t>(every);
    return parts::PairResult::Success;
}

inline void Ag3335::restart(int kind) {
    restarts++;
    last_restart_kind = kind;
    restart_since_ms_ = last_tick_ms_;
    restarting_ = true;
    if (kind < 3) return;
    factory_resets++;
    for (uint8_t& every : sentence_every) every = 1;
    solution_period_ms = kFactoryPeriodMs;
    constellations = 0;
    navigation_mode = 1;
    nmea_mode = 1;
    dgps_mode = 2;
    sbas_enabled = true;
    sleep_locked = false;
    pps_type = kPpsUnstated;
    pps_width_ms = 0;
}

inline void Ag3335::acknowledge(uint16_t id, parts::PairResult result) {
    if (acks_to_drop > 0) {
        acks_to_drop--;
        return;
    }
    char line[32];
    int written = format_string(line, "$PAIR001,");
    written += format_unsigned(line + written, id, 3);
    line[written++] = ',';
    written += format_unsigned(line + written, static_cast<uint32_t>(result), 1);
    finish_sentence(line, written);
    if (id == 21 && result == parts::PairResult::Success) emit_setting();
    if (id == 105 && result == parts::PairResult::Success) emit_dual_band();
}

inline void Ag3335::emit_dual_band() {
    char line[32];
    int written = format_string(line, "$PAIR105,");
    line[written++] = dual_band ? '1' : '0';
    finish_sentence(line, written);
}

inline void Ag3335::emit_setting() {
    char line[96];
    int written = format_string(line, "$PAIR021,");
    written += format_string(line + written, project_version);
    line[written++] = ',';
    line[written++] = frequency;
    written += format_string(line + written, ",N");
    finish_sentence(line, written);
}

inline void Ag3335::emit_burst() {
    const uint32_t solution = solutions_++;
    const auto due = [&](int type) {
        return sentence_every[type] != 0 && solution % sentence_every[type] == 0;
    };
    if (due(kGga)) emit_gga_sentence("GN", latitude_1e7, fix_valid, true);
    if (due(kGll)) emit_gll_sentence("GN", latitude_1e7, fix_valid, true);
    if (due(kGsa)) emit_gsa();
    if (due(kGsv))
        emit_gsv_sentence("GP", satellites_in_view, 1, satellites_in_view, 40, 3, false, '1');
    if (due(kRmc))
        emit_rmc_sentence("GN", latitude_1e7, fix_valid, true, true, true,
                          fix_valid ? ",,,A,V" : ",,,N,V");
    if (due(kVtg)) emit_vtg_sentence("GN", fix_valid, true);
    if (due(kZda)) emit_zda();
}

inline void Ag3335::emit_gsa() {
    struct System {
        uint8_t bit;
        uint8_t id;
        uint8_t first_satellite;
    };
    static constexpr System kSystems[] = {
        {kGps, 1, 1}, {kGlonass, 2, 65}, {kGalileo, 3, 1}, {kBeidou, 4, 1}, {kNavic, 6, 1},
    };
    int emitted = 0;
    for (const System& system : kSystems)
        if (constellations == 0 || (constellations & system.bit) != 0) emitted++;
    const uint8_t budget = fix_valid ? satellites : uint8_t{0};
    int remainder = emitted > 0 ? budget % emitted : 0;
    for (const System& system : kSystems) {
        if (constellations != 0 && (constellations & system.bit) == 0) continue;
        int used = budget / emitted + (remainder > 0 ? 1 : 0);
        if (remainder > 0) remainder--;
        used = std::min(used, kGsaSlots);
        emit_gsa_sentence(fix_valid ? 3u : 1u, system.id, system.first_satellite,
                          static_cast<uint8_t>(used), fix_valid && used > 0);
    }
}

inline void Ag3335::emit_zda() {
    char line[64];
    int written = format_string(line, "$GNZDA,");
    written += put_stamp(line + written);
    line[written++] = ',';
    line[written++] = date[0];
    line[written++] = date[1];
    line[written++] = ',';
    line[written++] = date[2];
    line[written++] = date[3];
    line[written++] = ',';
    written += format_string(line + written, date[4] >= '7' ? "19" : "20");
    line[written++] = date[4];
    line[written++] = date[5];
    written += format_string(line + written, ",,");
    finish_sentence(line, written);
}

}

#endif
