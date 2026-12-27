#include "protocols/ogn_aprs/frame.h"

#include <string_view>

#include "protocols/common/geometry.h"

namespace skyblip::ogn_aprs {

using wire::Status;

namespace {

constexpr size_t kCallsignPrefixChars = 3;
constexpr size_t kAddressChars = 6;
constexpr size_t kCallsignChars = kCallsignPrefixChars + kAddressChars;
constexpr uint32_t kMaxAdslTable = 0x3Fu;
constexpr size_t kIdentityChars = 8;
constexpr size_t kPositionChars = 26;
constexpr size_t kMotionChars = 7;
constexpr size_t kAltitudeChars = 6;
constexpr size_t kMostDigits = 6;
constexpr int64_t kThousandthsPerMinute = 1000;
constexpr int64_t kThousandthsPerDegree = 60 * kThousandthsPerMinute;
constexpr int64_t kMaxLatitudeThousandths = 90 * kThousandthsPerDegree;
constexpr int64_t kMaxLongitudeThousandths = 180 * kThousandthsPerDegree;
constexpr int32_t kDegrees1e7 = 10000000;

bool starts_with(std::string_view text, std::string_view prefix) {
    return text.substr(0, prefix.size()) == prefix;
}

bool ends_with(std::string_view text, std::string_view suffix) {
    return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

bool read_digits(std::string_view text, int32_t& out) {
    if (text.empty() || text.size() > kMostDigits) return false;
    int32_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    out = value;
    return true;
}

bool read_signed(std::string_view text, int32_t& out) {
    if (text.empty()) return false;
    const bool negative = text.front() == '-';
    if (negative || text.front() == '+') text.remove_prefix(1);
    int32_t magnitude = 0;
    if (!read_digits(text, magnitude)) return false;
    out = negative ? -magnitude : magnitude;
    return true;
}

bool read_signed_tenths(std::string_view text, int32_t& out) {
    const size_t dot = text.find('.');
    if (dot == std::string_view::npos || dot + 2 != text.size()) return false;
    const bool negative = starts_with(text, "-");
    int32_t whole = 0;
    int32_t tenths = 0;
    if (!read_signed(text.substr(0, dot), whole) || !read_digits(text.substr(dot + 1), tenths))
        return false;
    out = whole * 10 + (negative ? -tenths : tenths);
    return true;
}

bool read_hex(std::string_view text, uint32_t& out) {
    uint32_t value = 0;
    for (const char c : text) {
        uint32_t digit = 0;
        if (c >= '0' && c <= '9')
            digit = static_cast<uint32_t>(c - '0');
        else if (c >= 'A' && c <= 'F')
            digit = static_cast<uint32_t>(c - 'A') + 10;
        else if (c >= 'a' && c <= 'f')
            digit = static_cast<uint32_t>(c - 'a') + 10;
        else
            return false;
        value = (value << 4) | digit;
    }
    out = value;
    return true;
}

bool read_time(std::string_view text, Frame& out) {
    int32_t hh = 0;
    int32_t mm = 0;
    int32_t ss = 0;
    if (text[6] != 'h' || !read_digits(text.substr(0, 2), hh) ||
        !read_digits(text.substr(2, 2), mm) || !read_digits(text.substr(4, 2), ss))
        return false;
    if (hh > 23 || mm > 59 || ss > 59) return false;
    out.hh = static_cast<uint8_t>(hh);
    out.mm = static_cast<uint8_t>(mm);
    out.ss = static_cast<uint8_t>(ss);
    return true;
}

bool read_angle(std::string_view text, size_t degree_chars, int32_t ceiling_deg,
                int64_t& thousandths) {
    int32_t degrees = 0;
    int32_t minutes = 0;
    int32_t hundredths = 0;
    if (text[degree_chars + 2] != '.' || !read_digits(text.substr(0, degree_chars), degrees) ||
        !read_digits(text.substr(degree_chars, 2), minutes) ||
        !read_digits(text.substr(degree_chars + 3, 2), hundredths))
        return false;
    if (minutes > 59) return false;
    thousandths = degrees * kThousandthsPerDegree + minutes * kThousandthsPerMinute +
                  hundredths * int64_t{10};
    return thousandths <= ceiling_deg * kThousandthsPerDegree;
}

bool read_hemisphere(char letter, char positive, char negative, int32_t& sign) {
    if (letter != positive && letter != negative) return false;
    sign = letter == positive ? 1 : -1;
    return true;
}

int32_t degrees_1e7(int64_t thousandths, int32_t sign) {
    return static_cast<int32_t>(
        sign * wire::divide_rounded(thousandths * kDegrees1e7, kThousandthsPerDegree));
}

uint8_t address_type_of(std::string_view callsign_prefix) {
    if (callsign_prefix == "ICA") return kAddressTypeIcao;
    if (callsign_prefix == "FLR") return kAddressTypeFlarm;
    if (callsign_prefix == "OGN") return kAddressTypeOgn;
    return kAddressTypeRandom;
}

bool read_identity(std::string_view hex, Frame& out) {
    uint32_t identity = 0;
    if (hex.size() != kIdentityChars || !read_hex(hex, identity)) return false;
    const uint32_t details = identity >> 24;
    out.address = identity & 0xFFFFFFu;
    out.address_type = static_cast<uint8_t>(details & 0x03u);
    out.aircraft_type = static_cast<uint8_t>((details >> 2) & 0x0Fu);
    out.no_track = (details & 0x40u) != 0;
    out.stealth = (details & 0x80u) != 0;
    return true;
}

bool read_callsign(std::string_view callsign, Frame& out) {
    if (callsign.size() != kCallsignChars ||
        !read_hex(callsign.substr(kCallsignPrefixChars), out.address))
        return false;
    out.address_type = address_type_of(callsign.substr(0, kCallsignPrefixChars));
    return true;
}

void read_adsl_table(std::string_view callsign, Frame& out) {
    if (callsign.size() != kCallsignChars || callsign[0] != 'A') return;
    uint32_t table = 0;
    uint32_t address = 0;
    if (!read_hex(callsign.substr(1, 2), table) || table > kMaxAdslTable ||
        !read_hex(callsign.substr(kCallsignPrefixChars), address) || address != out.address)
        return;
    out.adsl_table_valid = true;
    out.adsl_table = static_cast<uint8_t>(table);
}

void read_motion(std::string_view& extension, Frame& out) {
    if (extension.size() < kMotionChars || extension[3] != '/') return;
    int32_t course_deg = 0;
    int32_t speed_kt = 0;
    const bool course = read_digits(extension.substr(0, 3), course_deg);
    const bool speed = read_digits(extension.substr(4, 3), speed_kt);
    out.speed_valid = speed;
    out.speed_kt = static_cast<uint16_t>(speed_kt);
    out.track_valid = course && course_deg >= 1 && course_deg <= 360;
    out.track_deg = static_cast<uint16_t>(out.track_valid ? course_deg % 360 : 0);
    extension.remove_prefix(kMotionChars);
}

void read_altitude(std::string_view extension, Frame& out) {
    constexpr std::string_view kMarker = "/A=";
    if (!starts_with(extension, kMarker)) return;
    extension.remove_prefix(kMarker.size());
    out.altitude_valid =
        extension.size() == kAltitudeChars && read_signed(extension, out.altitude_ft);
}

bool read_precision(std::string_view token, int64_t& latitude, int64_t& longitude) {
    if (token.size() != 5 || !starts_with(token, "!W") || token[4] != '!') return false;
    int32_t latitude_digit = 0;
    int32_t longitude_digit = 0;
    if (!read_digits(token.substr(2, 1), latitude_digit) ||
        !read_digits(token.substr(3, 1), longitude_digit))
        return false;
    latitude += latitude_digit;
    longitude += longitude_digit;
    return true;
}

void read_rates(std::string_view token, Frame& out) {
    if (token.front() != '+' && token.front() != '-') return;
    const std::string_view number = token.substr(0, token.size() - 3);
    if (ends_with(token, "fpm")) {
        out.climb_valid = read_signed(number, out.climb_fpm);
    } else if (ends_with(token, "rot")) {
        int32_t tenths = 0;
        out.turn_valid = read_signed_tenths(number, tenths);
        out.turn_cdps = tenths * (kCdpsPerRot / 10);
    }
}

std::string_view next_token(std::string_view& text) {
    while (starts_with(text, " ")) text.remove_prefix(1);
    const std::string_view token = text.substr(0, text.find(' '));
    text.remove_prefix(token.size());
    return token;
}

}

Status parse(const char* line, size_t length, Frame& out) {
    out = Frame{};
    if (line == nullptr) return Status::Invalid;
    std::string_view text(line, length);
    while (ends_with(text, "\n") || ends_with(text, "\r")) text.remove_suffix(1);
    if (starts_with(text, "#")) return Status::Unsupported;

    const size_t header_end = text.find(':');
    if (header_end == std::string_view::npos) return Status::Invalid;
    const std::string_view header = text.substr(0, header_end);
    const size_t callsign_end = header.find('>');
    if (callsign_end == std::string_view::npos) return Status::Invalid;

    std::string_view body = text.substr(header_end + 1);
    if (body.empty()) return Status::Invalid;
    if (body.front() != '/') return Status::Unsupported;
    body.remove_prefix(1);
    if (body.size() < kPositionChars) return Status::Invalid;

    Frame frame;
    int64_t latitude = 0;
    int64_t longitude = 0;
    int32_t latitude_sign = 1;
    int32_t longitude_sign = 1;
    if (!read_time(body.substr(0, 7), frame) || !read_angle(body.substr(7, 7), 2, 90, latitude) ||
        !read_hemisphere(body[14], 'N', 'S', latitude_sign) ||
        !read_angle(body.substr(16, 8), 3, 180, longitude) ||
        !read_hemisphere(body[24], 'E', 'W', longitude_sign))
        return Status::Invalid;
    const char symbol_table = body[15];
    const char symbol = body[25];
    if (symbol_table == 'I' || symbol == '&' || symbol == '_') return Status::Unsupported;
    body.remove_prefix(kPositionChars);

    std::string_view extension = body.substr(0, body.find(' '));
    body.remove_prefix(extension.size());
    read_motion(extension, frame);
    read_altitude(extension, frame);

    bool identified = false;
    bool precision_applied = false;
    for (std::string_view token = next_token(body); !token.empty(); token = next_token(body)) {
        if (starts_with(token, "id")) {
            if (identified || !read_identity(token.substr(2), frame)) return Status::Invalid;
            identified = true;
        } else if (token.front() == '!') {
            if (read_precision(token, latitude, longitude)) {
                if (precision_applied) return Status::Invalid;
                precision_applied = true;
            }
        } else if (token.size() > 3) {
            read_rates(token, frame);
        }
    }
    if (latitude > kMaxLatitudeThousandths || longitude > kMaxLongitudeThousandths)
        return Status::Invalid;
    const std::string_view callsign = header.substr(0, callsign_end);
    if (!identified && !read_callsign(callsign, frame)) return Status::Invalid;
    read_adsl_table(callsign, frame);

    frame.latitude_1e7 = degrees_1e7(latitude, latitude_sign);
    frame.longitude_1e7 = degrees_1e7(longitude, longitude_sign);
    out = frame;
    return Status::Ok;
}

}
