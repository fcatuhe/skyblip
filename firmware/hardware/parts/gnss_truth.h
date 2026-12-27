#ifndef SKYBLIP_HARDWARE_PARTS_GNSS_TRUTH_H
#define SKYBLIP_HARDWARE_PARTS_GNSS_TRUTH_H

#include <cmath>
#include <cstdint>
#include <string>

#include "core/protocol/nmea_out.h"
#include "core/util/format.h"
#include "hardware/io/io.h"
#include "protocols/common/geometry.h"

namespace skyblip::models {

class GnssTruth {
   public:
    int32_t latitude_1e7{485000000};
    int32_t longitude_1e7{85000000};
    int32_t altitude_m{1000};
    int32_t geoid_separation_m{47};
    int32_t speed_mm_s{23150};
    int32_t track_deg{90};
    double turn_dps{0};
    int32_t climb_mm_s{0};
    uint32_t utc_seconds_of_day{12 * 3600 + 34 * 60 + 56};
    const char* date{"010125"};

    int32_t altitude_mm() const {
        return altitude_m * 1000 + static_cast<int32_t>(climbed_m_ * 1000);
    }
    double heading_deg() const { return track_deg + turned_deg_; }

   protected:
    void fly(int32_t elapsed_ms) {
        const double speed_mps = speed_mm_s / 1000.0;
        const double elapsed_s = elapsed_ms / 1000.0;
        const double track_rad = mid_step_track_deg(elapsed_s) * 3.14159265358979 / 180.0;
        advance_latitude(speed_mps * std::cos(track_rad) * elapsed_s);
        const double latitude_cosine = std::cos(latitude_1e7 / 1e7 * 3.14159265358979 / 180.0);
        if (latitude_cosine > 0.01)
            advance_longitude(speed_mps * std::sin(track_rad) * elapsed_s, latitude_cosine);
        advance_track(elapsed_s);
        advance_altitude(elapsed_s);
        advance_clock(elapsed_ms);
    }

    uint32_t knots_e2() const {
        return static_cast<uint32_t>(wire::divide_rounded<int64_t>(
            static_cast<int64_t>(speed_mm_s < 0 ? 0 : speed_mm_s) * 194384, 1000000));
    }

    uint32_t kmh_e2() const {
        return static_cast<uint32_t>(wire::divide_rounded<int64_t>(
            static_cast<int64_t>(speed_mm_s < 0 ? 0 : speed_mm_s) * 36, 100));
    }

    uint32_t heading_e2() const {
        const double wrapped = heading_deg() - 360.0 * static_cast<int>(heading_deg() / 360.0);
        const double positive = wrapped < 0 ? wrapped + 360.0 : wrapped;
        return static_cast<uint32_t>(std::lround(positive * 100.0)) % 36000u;
    }

    int32_t msl_dm() const {
        const int32_t msl_mm = altitude_mm() - geoid_separation_m * 1000;
        return (msl_mm >= 0 ? msl_mm + 50 : msl_mm - 50) / 100;
    }

    int put_time(char* out) const {
        int written = 0;
        written += format_unsigned(out + written, utc_seconds_of_day / 3600u, 2);
        written += format_unsigned(out + written, (utc_seconds_of_day / 60u) % 60u, 2);
        written += format_unsigned(out + written, utc_seconds_of_day % 60u, 2);
        return written;
    }

    uint32_t utc_ms() const { return seconds_of_day_ms_; }
    void align_utc_ms(uint32_t ms) { seconds_of_day_ms_ = ms % 1000u; }

   private:
    uint32_t seconds_of_day_ms_{0};
    double climbed_m_{0};
    double turned_deg_{0};
    double latitude_fraction_1e7_{0};
    double longitude_fraction_1e7_{0};

    double mid_step_track_deg(double elapsed_s) const {
        return track_deg + turn_dps * elapsed_s * 0.5;
    }

    void advance_latitude(double north_m) {
        latitude_fraction_1e7_ += north_m * 1e7 / 111320.0;
        const int32_t whole = static_cast<int32_t>(latitude_fraction_1e7_);
        latitude_fraction_1e7_ -= whole;
        latitude_1e7 += whole;
    }

    void advance_longitude(double east_m, double latitude_cosine) {
        longitude_fraction_1e7_ += east_m * 1e7 / (111320.0 * latitude_cosine);
        const int32_t whole = static_cast<int32_t>(longitude_fraction_1e7_);
        longitude_fraction_1e7_ -= whole;
        longitude_1e7 += whole;
    }

    void advance_track(double elapsed_s) {
        turned_deg_ += turn_dps * elapsed_s;
        const int32_t whole_deg = static_cast<int32_t>(turned_deg_);
        turned_deg_ -= whole_deg;
        track_deg = ((track_deg + whole_deg) % 360 + 360) % 360;
    }

    void advance_altitude(double elapsed_s) {
        climbed_m_ += climb_mm_s * elapsed_s / 1000.0;
        const int32_t whole_m = static_cast<int32_t>(climbed_m_);
        altitude_m += whole_m;
        climbed_m_ -= whole_m;
    }

    void advance_clock(int32_t elapsed_ms) {
        seconds_of_day_ms_ += static_cast<uint32_t>(elapsed_ms);
        utc_seconds_of_day = (utc_seconds_of_day + seconds_of_day_ms_ / 1000u) % 86400u;
        seconds_of_day_ms_ %= 1000u;
    }
};

class GnssModel : public io::Uart, public GnssTruth {
   public:
    static constexpr int kGsaSlots = 12;
    static constexpr uint32_t kFactoryPeriodMs = 1000;

    bool fix_valid{true};
    uint8_t satellites;
    uint16_t hdop_e2;
    uint16_t vdop_e2;
    uint16_t pdop_e2;
    bool emit_geoid_separation{true};

    uint32_t solution_period_ms{kFactoryPeriodMs};
    uint8_t constellations{0};
    uint32_t commands_seen{0};
    uint32_t commands_rejected{0};
    uint32_t restarts{0};
    uint32_t factory_resets{0};
    int last_restart_kind{-1};

    const std::string& heard() const { return heard_; }

    size_t read(uint8_t* out, size_t capacity) override {
        const size_t count = pending_.size() < capacity ? pending_.size() : capacity;
        for (size_t i = 0; i < count; i++) out[i] = static_cast<uint8_t>(pending_[i]);
        pending_.erase(0, count);
        return count;
    }
    size_t available() override { return pending_.size(); }

   protected:
    static constexpr int kCommandBytes = 64;

    GnssModel(uint8_t default_satellites, uint16_t default_hdop_e2, uint16_t default_vdop_e2,
              uint16_t default_pdop_e2)
        : satellites(default_satellites),
          hdop_e2(default_hdop_e2),
          vdop_e2(default_vdop_e2),
          pdop_e2(default_pdop_e2) {}

    char command_[kCommandBytes]{};
    int command_length_{0};
    uint32_t last_tick_ms_{0};
    uint32_t solutions_{0};
    std::string heard_;
    std::string pending_;
    uint32_t last_ms_{0};
    bool armed_{false};

    template <typename OnCommand>
    void feed_command_byte(char character, OnCommand&& on_command) {
        if (character == '$') {
            command_length_ = 0;
            command_[command_length_++] = character;
        } else if (character == '\r' || character == '\n') {
            if (command_length_ > 0) {
                command_[command_length_] = 0;
                on_command();
            }
            command_length_ = 0;
        } else if (command_length_ > 0 && command_length_ < kCommandBytes - 1) {
            command_[command_length_++] = character;
        }
    }

    static uint32_t argument(const char* text, int at) {
        uint32_t value = 0;
        for (int i = at; text[i] >= '0' && text[i] <= '9'; i++)
            value = value * 10 + static_cast<uint32_t>(text[i] - '0');
        return value;
    }

    virtual void emit_line(const char* line, int bytes) {
        pending_.append(line, static_cast<size_t>(bytes));
    }

    virtual int put_stamp(char* out) const {
        int written = put_time(out);
        written += format_string(out + written, ".000");
        return written;
    }

    void finish_sentence(char* line, int written) {
        emit_line(line, protocol::nmea_finish(line, written));
    }

    void emit_gga_sentence(const char* talker, int32_t lat_1e7, bool valid,
                           bool blank_when_invalid) {
        char line[128];
        int written = format_string(line, "$");
        written += format_string(line + written, talker);
        written += format_string(line + written, "GGA,");
        written += put_stamp(line + written);
        if (!valid && blank_when_invalid) {
            written += format_string(line + written, ",,,,,0,0,,,M,,M,,");
            finish_sentence(line, written);
            return;
        }
        line[written++] = ',';
        written += format_nmea_latitude(line + written, lat_1e7);
        line[written++] = ',';
        written += format_nmea_longitude(line + written, longitude_1e7);
        line[written++] = ',';
        written += format_unsigned(line + written, valid ? 1u : 0u, 1);
        line[written++] = ',';
        written += format_unsigned(line + written, valid ? satellites : uint8_t{0}, 2);
        line[written++] = ',';
        written += format_unsigned(line + written, hdop_e2, 1, 2);
        line[written++] = ',';
        written += format_signed(line + written, msl_dm(), 1, 1, false);
        written += format_string(line + written, ",M,");
        if (emit_geoid_separation)
            written += format_signed(line + written, geoid_separation_m * 10, 1, 1, false);
        written += format_string(line + written, ",M,,");
        finish_sentence(line, written);
    }

    void emit_gll_sentence(const char* talker, int32_t lat_1e7, bool valid,
                           bool blank_when_invalid) {
        char line[128];
        int written = format_string(line, "$");
        written += format_string(line + written, talker);
        written += format_string(line + written, "GLL,");
        if (valid || !blank_when_invalid) {
            written += format_nmea_latitude(line + written, lat_1e7);
            line[written++] = ',';
            written += format_nmea_longitude(line + written, longitude_1e7);
            line[written++] = ',';
        } else {
            written += format_string(line + written, ",,,,");
        }
        written += put_stamp(line + written);
        written += format_string(line + written, valid ? ",A,A" : ",V,N");
        finish_sentence(line, written);
    }

    void emit_gsa_sentence(uint8_t fix_type, uint8_t system_id, uint8_t first_id, uint8_t used,
                           bool include_dop) {
        char line[128];
        int written = format_string(line, "$GNGSA,A,");
        written += format_unsigned(line + written, fix_type, 1);
        for (int slot = 0; slot < kGsaSlots; slot++) {
            line[written++] = ',';
            if (slot < used)
                written +=
                    format_unsigned(line + written, static_cast<uint32_t>(first_id + slot), 2);
        }
        line[written++] = ',';
        if (include_dop) {
            written += format_unsigned(line + written, pdop_e2, 1, 2);
            line[written++] = ',';
            written += format_unsigned(line + written, hdop_e2, 1, 2);
            line[written++] = ',';
            written += format_unsigned(line + written, vdop_e2, 1, 2);
        } else {
            written += format_string(line + written, ",,");
        }
        line[written++] = ',';
        written += format_unsigned(line + written, system_id, 1);
        finish_sentence(line, written);
    }

    void emit_gsv_sentence(const char* talker, uint8_t in_view, uint8_t first_id, uint8_t tracked,
                           uint8_t cn0_base, uint8_t elev_step, bool wrap_elev, char signal_id) {
        if (in_view == 0) return;
        const int sentences = (in_view + 3) / 4;
        uint8_t at = 0;
        for (int number = 1; number <= sentences; number++) {
            char line[128];
            int written = format_string(line, "$");
            written += format_string(line + written, talker);
            written += format_string(line + written, "GSV,");
            written += format_unsigned(line + written, static_cast<uint32_t>(sentences), 1);
            line[written++] = ',';
            written += format_unsigned(line + written, static_cast<uint32_t>(number), 1);
            line[written++] = ',';
            written += format_unsigned(line + written, in_view, 2);
            for (int slot = 0; slot < 4 && at < in_view; slot++, at++) {
                line[written++] = ',';
                written += format_unsigned(line + written, static_cast<uint32_t>(first_id + at), 2);
                line[written++] = ',';
                const uint32_t elev =
                    15u + (wrap_elev ? static_cast<uint32_t>((at * elev_step) % 70)
                                     : static_cast<uint32_t>(at * elev_step));
                written += format_unsigned(line + written, elev, 2);
                line[written++] = ',';
                written +=
                    format_unsigned(line + written, static_cast<uint32_t>((at * 47) % 360), 3);
                line[written++] = ',';
                if (at < tracked)
                    written +=
                        format_unsigned(line + written, static_cast<uint32_t>(cn0_base - at), 2);
            }
            line[written++] = ',';
            line[written++] = signal_id;
            finish_sentence(line, written);
        }
    }

    void emit_rmc_sentence(const char* talker, int32_t lat_1e7, bool valid, bool blank_when_invalid,
                           bool with_speed, bool with_course, const char* tail) {
        char line[128];
        int written = format_string(line, "$");
        written += format_string(line + written, talker);
        written += format_string(line + written, "RMC,");
        written += put_stamp(line + written);
        if (valid || !blank_when_invalid) {
            written += format_string(line + written, valid ? ",A," : ",V,");
            written += format_nmea_latitude(line + written, lat_1e7);
            line[written++] = ',';
            written += format_nmea_longitude(line + written, longitude_1e7);
            line[written++] = ',';
            if (with_speed) written += format_unsigned(line + written, knots_e2(), 1, 2);
            line[written++] = ',';
            if (with_course) written += format_unsigned(line + written, heading_e2(), 1, 2);
        } else {
            written += format_string(line + written, ",V,,,,,,");
        }
        line[written++] = ',';
        written += format_string(line + written, date);
        written += format_string(line + written, tail);
        finish_sentence(line, written);
    }

    void emit_vtg_sentence(const char* talker, bool valid, bool blank_when_invalid) {
        char line[128];
        int written = format_string(line, "$");
        written += format_string(line + written, talker);
        written += format_string(line + written, "VTG,");
        if (!valid && blank_when_invalid) {
            written += format_string(line + written, ",T,,M,,N,,K,N");
            finish_sentence(line, written);
            return;
        }
        written += format_unsigned(line + written, heading_e2(), 1, 2);
        written += format_string(line + written, ",T,,M,");
        written += format_unsigned(line + written, knots_e2(), 1, 2);
        written += format_string(line + written, ",N,");
        written += format_unsigned(line + written, kmh_e2(), 1, 2);
        written += format_string(line + written, ",K,A");
        finish_sentence(line, written);
    }
};

}

#endif
