#ifndef SKYBLIP_HARDWARE_MODEL_L76K_SENTENCES_H
#define SKYBLIP_HARDWARE_MODEL_L76K_SENTENCES_H

#include <cstring>

#include "core/protocol/nmea_out.h"
#include "core/util/format.h"
#include "hardware/parts/l76k/model.h"

namespace skyblip::models {

inline void L76k::emit_burst() {
    if (time_lost) {
        const char* gga = "$GNGGA,,,,,,0,00,25.5,,,,,,*64\r\n";
        const char* rmc = "$GNRMC,,V,,,,,,,,,,N,V*37\r\n";
        emit_line(gga, static_cast<int>(std::strlen(gga)));
        emit_line(rmc, static_cast<int>(std::strlen(rmc)));
        return;
    }
    step_walk();
    const bool gsa_due = gsa_enabled() && solutions_ % gsa_every == 0;
    const bool gsv_due = gsv_enabled() && solutions_ % gsv_every == 0;
    solutions_++;
    const int32_t lat = walked_latitude_1e7();
    const bool valid = solving();
    if (gga_enabled) emit_gga_sentence("GP", lat, valid, false);
    if (gll_enabled) emit_gll_sentence("GP", lat, valid, false);
    if (gsa_due) emit_gsa();
    if (gsv_due) emit_gsv();
    if (rmc_enabled) emit_rmc_sentence("GP", lat, valid, false, emit_speed, emit_course, ",,,A");
    if (vtg_enabled) emit_vtg_sentence("GP", valid, false);
}

inline void L76k::emit_version() {
    char line[128];
    int written = format_string(line, "$GPTXT,01,01,02,SW=");
    written += format_string(line + written, firmware_version);
    finish_sentence(line, written);
}

inline void L76k::emit_gsa() {
    const uint8_t budget = solving() ? satellites : uint8_t{0};
    const uint8_t in_view = static_cast<uint8_t>(gps_in_view + beidou_in_view + glonass_in_view);
    const uint8_t gps = share_of_solution(budget, gps_in_view, in_view);
    const uint8_t beidou = share_of_solution(budget, beidou_in_view, in_view);
    emit_gsa_for(1, 1, gps_in_view, gps);
    emit_gsa_for(4, 7, beidou_in_view, beidou);
    emit_gsa_for(2, 65, glonass_in_view, static_cast<uint8_t>(budget - gps - beidou));
}

inline uint8_t L76k::share_of_solution(uint8_t budget, uint8_t in_view, uint8_t total_in_view) {
    if (total_in_view == 0) return 0;
    return static_cast<uint8_t>(budget * in_view / total_in_view);
}

inline void L76k::emit_gsa_for(uint8_t system_id, uint8_t first_id, uint8_t in_view,
                               uint8_t budget) {
    const uint8_t used = budget < in_view ? budget : in_view;
    const uint8_t fix_type = solving() ? (solves_height ? 3u : 2u) : 1u;
    emit_gsa_sentence(fix_type, system_id, first_id, used, solving() && used > 0);
}

inline void L76k::emit_gsv() {
    emit_gsv_sentence("GP", gps_in_view, 1, tracked_of(gps_in_view), cn0_dbhz_base, 7, true, '0');
    emit_gsv_sentence("BD", beidou_in_view, 7, tracked_of(beidou_in_view), cn0_dbhz_base, 7, true,
                      '0');
    emit_gsv_sentence("GL", glonass_in_view, 65, tracked_of(glonass_in_view), cn0_dbhz_base, 7,
                      true, '0');
}

inline uint8_t L76k::tracked_of(uint8_t in_view) const {
    return solving() ? in_view : static_cast<uint8_t>(in_view / 2);
}

}

#endif
