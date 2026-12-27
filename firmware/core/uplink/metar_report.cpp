#include "core/uplink/metar_report.h"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "core/util/format.h"
#include "core/util/json.h"
#include "protocols/common/geometry.h"

namespace skyblip::uplink {

namespace {

constexpr uint8_t kDegreeFractionDigits = 4;
constexpr int32_t kE7PerFourthDecimal = 1000;
constexpr char kMetarPathPrefix[] = "/briefing/skypost/metar?lat=";
constexpr char kMetarLonSeparator[] = "&lon=";

bool valid_icao(std::string_view word) {
    return word.size() == ports::MetarReport::kIcaoBytes &&
           std::all_of(word.begin(), word.end(),
                       [](char letter) { return letter >= 'A' && letter <= 'Z'; });
}

}

size_t format_metar_path(char* out, size_t capacity, int32_t latitude_1e7, int32_t longitude_1e7) {
    char buffer[kMetarPathBytes];
    int at = format_string(buffer, kMetarPathPrefix);
    at += format_signed(buffer + at, wire::divide_rounded(latitude_1e7, kE7PerFourthDecimal), 1,
                        kDegreeFractionDigits, false);
    at += format_string(buffer + at, kMetarLonSeparator);
    at += format_signed(buffer + at, wire::divide_rounded(longitude_1e7, kE7PerFourthDecimal), 1,
                        kDegreeFractionDigits, false);
    buffer[at] = '\0';
    const size_t bytes = static_cast<size_t>(at);
    if (capacity <= bytes) return 0;
    std::memcpy(out, buffer, bytes + 1);
    return bytes;
}

Status parse_metar_report(const char* text, size_t bytes, ports::MetarReport& out) {
    if (text == nullptr) return Status::Invalid;
    json::Cursor cursor{std::string_view(text, bytes)};
    if (!cursor.take('{')) return Status::Invalid;

    ports::MetarReport report{};
    bool has_icao = false;
    bool has_distance = false;
    bool has_qnh = false;
    bool has_observed = false;

    if (!cursor.take('}')) {
        for (;;) {
            std::string_view key;
            if (!cursor.string(key) || !cursor.take(':')) return Status::Invalid;
            if (key == "icao") {
                std::string_view icao;
                if (has_icao || !cursor.string(icao) || !valid_icao(icao)) return Status::Invalid;
                std::memcpy(report.icao, icao.data(), ports::MetarReport::kIcaoBytes);
                report.icao[ports::MetarReport::kIcaoBytes] = '\0';
                has_icao = true;
            } else if (key == "distance_km") {
                uint32_t value = 0;
                if (has_distance || !cursor.number(value) || value > kMetarDistanceCeilingKm)
                    return Status::Invalid;
                report.distance_km = static_cast<uint16_t>(value);
                has_distance = true;
            } else if (key == "observed_utc_s") {
                uint32_t value = 0;
                if (has_observed || !cursor.number(value) || value == 0) return Status::Invalid;
                report.observed_utc_s = value;
                has_observed = true;
            } else if (key == "qnh_hpa") {
                uint32_t value = 0;
                if (has_qnh || !cursor.number(value) || value < kMetarQnhFloorHpa ||
                    value > kMetarQnhCeilingHpa)
                    return Status::Invalid;
                report.qnh_hpa = static_cast<uint16_t>(value);
                has_qnh = true;
            } else if (!cursor.skip_value()) {
                return Status::Invalid;
            }
            if (cursor.take('}')) break;
            if (!cursor.take(',')) return Status::Invalid;
        }
    }

    if (!has_icao || !has_qnh || !has_observed) return Status::Invalid;
    out = report;
    return Status::Ok;
}

}
