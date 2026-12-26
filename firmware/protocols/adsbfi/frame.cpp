#include "protocols/adsbfi/frame.h"

#include <cstdint>
#include <string_view>

#include "protocols/common/geometry.h"

namespace skyblip::adsbfi {

using wire::Status;

namespace {

constexpr int kDeepestNesting = 32;
constexpr size_t kAddressChars = 6;
constexpr int64_t kMantissaCeiling = 100000000000000000;
constexpr int kLargestExponent = 18;
constexpr int kExponentCeiling = 1000;

constexpr int64_t kLatitudeCeiling1e7 = 900000000;
constexpr int64_t kLongitudeCeiling1e7 = 1800000000;
constexpr int64_t kSeenPosCeilingDs = 36000;
constexpr int64_t kAltitudeFloorFt = -5000;
constexpr int64_t kAltitudeCeilingFt = 200000;
constexpr int64_t kSpeedCeilingDkt = 30000;
constexpr int64_t kTurnDdeg = 3600;
constexpr int64_t kClimbCeilingFpm = 100000;
constexpr int64_t kUtcCeilingMs = int64_t{UINT32_MAX} * 1000;

struct Decimal {
    int64_t mantissa{0};
    int exponent{0};
};

bool is_digit(char c) { return c >= '0' && c <= '9'; }

bool scaled(const Decimal& decimal, int scale, int64_t& out) {
    int64_t value = decimal.mantissa;
    const int shift = decimal.exponent + scale;
    if (value == 0 || shift < -kLargestExponent) {
        out = 0;
        return true;
    }
    if (shift < 0) {
        int64_t divisor = 1;
        for (int i = shift; i < 0; i++) divisor *= 10;
        out = wire::divide_rounded(value, divisor);
        return true;
    }
    for (int i = 0; i < shift; i++) {
        if (value > INT64_MAX / 10 || value < INT64_MIN / 10) return false;
        value *= 10;
    }
    out = value;
    return true;
}

class Reader {
   public:
    explicit Reader(std::string_view text) : text_(text) {}

    char peek() {
        while (at_ < text_.size() && is_space(text_[at_])) at_++;
        return at_ < text_.size() ? text_[at_] : '\0';
    }

    bool take(char expected) {
        if (peek() != expected) return false;
        at_++;
        return true;
    }

    bool finished() {
        peek();
        return at_ == text_.size();
    }

    bool string(std::string_view& out) {
        if (!take('"')) return false;
        const size_t start = at_;
        while (at_ < text_.size() && text_[at_] != '"') at_ += text_[at_] == '\\' ? 2 : 1;
        if (at_ >= text_.size()) return false;
        out = text_.substr(start, at_ - start);
        at_++;
        return true;
    }

    bool number(Decimal& out) {
        out = Decimal{};
        const bool negative = take('-');
        int digits = 0;
        while (next_is_digit()) {
            push(out, text_[at_++], false);
            digits++;
        }
        if (digits == 0) return false;
        if (at_ < text_.size() && text_[at_] == '.') {
            at_++;
            if (!next_is_digit()) return false;
            while (next_is_digit()) push(out, text_[at_++], true);
        }
        if (!exponent(out)) return false;
        if (negative) out.mantissa = -out.mantissa;
        return true;
    }

    bool skip() {
        uint32_t objects = 0;
        int depth = 0;
        do {
            const char next = peek();
            if (next == '{' || next == '[') {
                if (depth == kDeepestNesting) return false;
                objects = (objects << 1) | (next == '{' ? 1u : 0u);
                depth++;
                at_++;
                if (!key_or_close(objects, depth, true)) return false;
                if (opened_) continue;
            } else if (!scalar(next)) {
                return false;
            }
            while (depth > 0) {
                if (!key_or_close(objects, depth, false)) return false;
                if (opened_) break;
            }
        } while (depth > 0);
        return true;
    }

   private:
    std::string_view text_;
    size_t at_{0};
    bool opened_{false};

    static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

    bool next_is_digit() const { return at_ < text_.size() && is_digit(text_[at_]); }

    static void push(Decimal& out, char digit, bool fraction) {
        if (out.mantissa >= kMantissaCeiling) {
            if (!fraction && out.exponent < kExponentCeiling) out.exponent++;
            return;
        }
        out.mantissa = out.mantissa * 10 + (digit - '0');
        if (fraction) out.exponent--;
    }

    bool exponent(Decimal& out) {
        if (at_ >= text_.size() || (text_[at_] != 'e' && text_[at_] != 'E')) return true;
        at_++;
        bool negative = false;
        if (at_ < text_.size() && (text_[at_] == '+' || text_[at_] == '-'))
            negative = text_[at_++] == '-';
        if (!next_is_digit()) return false;
        int value = 0;
        while (next_is_digit()) {
            const int digit = text_[at_++] - '0';
            if (value < kExponentCeiling) value = value * 10 + digit;
        }
        out.exponent += negative ? -value : value;
        return true;
    }

    bool word(std::string_view expected) {
        if (text_.substr(at_, expected.size()) != expected) return false;
        at_ += expected.size();
        return true;
    }

    bool scalar(char next) {
        std::string_view text;
        Decimal decimal;
        switch (next) {
            case '"': return string(text);
            case 't': return word("true");
            case 'f': return word("false");
            case 'n': return word("null");
            default: return number(decimal);
        }
    }

    bool key_or_close(uint32_t& objects, int& depth, bool first) {
        const bool object = (objects & 1u) != 0;
        opened_ = false;
        if (take(object ? '}' : ']')) {
            objects >>= 1;
            depth--;
            return true;
        }
        if (!first && !take(',')) return false;
        opened_ = true;
        std::string_view key;
        return !object || (string(key) && take(':'));
    }
};

bool read_address(std::string_view text, Record& out) {
    const bool non_icao = !text.empty() && text.front() == '~';
    if (non_icao) text.remove_prefix(1);
    if (text.size() != kAddressChars) return false;
    uint32_t address = 0;
    for (const char c : text) {
        uint32_t digit = 0;
        if (is_digit(c))
            digit = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f')
            digit = static_cast<uint32_t>(c - 'a') + 10;
        else if (c >= 'A' && c <= 'F')
            digit = static_cast<uint32_t>(c - 'A') + 10;
        else
            return false;
        address = (address << 4) | digit;
    }
    out.address = address;
    out.non_icao = non_icao;
    return true;
}

void read_category(std::string_view text, Record& out) {
    if (text.size() != 2 || text[0] < 'A' || text[0] > 'D' || text[1] < '0' || text[1] > '7')
        return;
    out.emitter_type_code = static_cast<uint8_t>(4 - (text[0] - 'A'));
    out.emitter_category = static_cast<uint8_t>(text[1] - '0');
}

bool read_callsign(std::string_view text, char out[Record::kCallsignBytes + 1]) {
    while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
    if (text.empty() || text.size() > Record::kCallsignBytes) return false;
    char cleaned[Record::kCallsignBytes + 1]{};
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
        if (!allowed) return false;
        cleaned[i] = c;
    }
    for (size_t i = 0; i <= Record::kCallsignBytes; i++) out[i] = cleaned[i];
    return true;
}

bool read_bounded(Reader& reader, int scale, int64_t floor, int64_t ceiling, bool& valid,
                  int32_t& out) {
    const char next = reader.peek();
    if (next != '-' && !is_digit(next)) return reader.skip();
    Decimal decimal;
    if (!reader.number(decimal)) return false;
    int64_t value = 0;
    valid = scaled(decimal, scale, value) && value >= floor && value <= ceiling;
    out = valid ? static_cast<int32_t>(value) : 0;
    return true;
}

class RecordReader {
   public:
    explicit RecordReader(Reader& reader) : reader_(reader) {}

    bool read(Record& out, bool& identified) {
        out = Record{};
        identified = false;
        if (reader_.peek() != '{') return reader_.skip();
        reader_.take('{');
        if (reader_.take('}')) return true;
        do {
            std::string_view key;
            if (!reader_.string(key) || !reader_.take(':') || !field(key, out, identified))
                return false;
        } while (reader_.take(','));
        out.position_valid = latitude_valid_ && longitude_valid_;
        if (!out.position_valid) out.latitude_1e7 = out.longitude_1e7 = 0;
        out.climb_geometric = geom_rate_valid_;
        out.climb_valid = geom_rate_valid_ || baro_rate_valid_;
        out.climb_fpm = geom_rate_valid_ ? geom_rate_fpm_ : baro_rate_fpm_;
        if (flight_valid_) {
            for (size_t i = 0; i <= Record::kCallsignBytes; i++) out.callsign[i] = flight_[i];
        } else if (registration_valid_) {
            for (size_t i = 0; i <= Record::kCallsignBytes; i++) out.callsign[i] = registration_[i];
        }
        return reader_.take('}');
    }

   private:
    Reader& reader_;
    bool latitude_valid_{false};
    bool longitude_valid_{false};
    bool geom_rate_valid_{false};
    bool baro_rate_valid_{false};
    int32_t geom_rate_fpm_{0};
    int32_t baro_rate_fpm_{0};
    bool flight_valid_{false};
    bool registration_valid_{false};
    char flight_[Record::kCallsignBytes + 1]{};
    char registration_[Record::kCallsignBytes + 1]{};

    bool field(std::string_view key, Record& out, bool& identified) {
        if (key == "hex" || key == "category" || key == "alt_baro" || key == "flight" ||
            key == "r") {
            if (reader_.peek() == '"') return word_field(key, out, identified);
            if (key != "alt_baro") return reader_.skip();
            return read_bounded(reader_, 0, kAltitudeFloorFt, kAltitudeCeilingFt,
                                out.alt_baro_valid, out.alt_baro_ft);
        }
        if (key == "lat")
            return read_bounded(reader_, 7, -kLatitudeCeiling1e7, kLatitudeCeiling1e7,
                                latitude_valid_, out.latitude_1e7);
        if (key == "lon")
            return read_bounded(reader_, 7, -kLongitudeCeiling1e7, kLongitudeCeiling1e7,
                                longitude_valid_, out.longitude_1e7);
        if (key == "seen_pos")
            return read_bounded(reader_, 1, 0, kSeenPosCeilingDs, out.seen_pos_valid,
                                out.seen_pos_ds);
        if (key == "alt_geom")
            return read_bounded(reader_, 0, kAltitudeFloorFt, kAltitudeCeilingFt,
                                out.alt_geom_valid, out.alt_geom_ft);
        if (key == "gs")
            return read_bounded(reader_, 1, 0, kSpeedCeilingDkt, out.speed_valid, out.speed_dkt);
        if (key == "track") {
            const bool read =
                read_bounded(reader_, 1, 0, kTurnDdeg, out.track_valid, out.track_ddeg);
            out.track_ddeg %= static_cast<int32_t>(kTurnDdeg);
            return read;
        }
        if (key == "geom_rate")
            return read_bounded(reader_, 0, -kClimbCeilingFpm, kClimbCeilingFpm, geom_rate_valid_,
                                geom_rate_fpm_);
        if (key == "baro_rate")
            return read_bounded(reader_, 0, -kClimbCeilingFpm, kClimbCeilingFpm, baro_rate_valid_,
                                baro_rate_fpm_);
        return reader_.skip();
    }

    bool word_field(std::string_view key, Record& out, bool& identified) {
        std::string_view text;
        if (!reader_.string(text)) return false;
        if (key == "hex")
            identified = read_address(text, out);
        else if (key == "category")
            read_category(text, out);
        else if (key == "flight")
            flight_valid_ = read_callsign(text, flight_);
        else if (key == "r")
            registration_valid_ = read_callsign(text, registration_);
        else
            out.on_ground = text == "ground";
        return true;
    }
};

struct Batch {
    Record* out;
    int capacity;
    int count{0};
    bool listed{false};
    bool full{false};
};

bool read_aircraft(Reader& reader, Batch& batch) {
    if (!reader.take('[')) return false;
    if (reader.take(']')) return true;
    do {
        Record record;
        bool identified = false;
        if (!RecordReader(reader).read(record, identified)) return false;
        if (!identified) continue;
        if (batch.count < batch.capacity)
            batch.out[batch.count++] = record;
        else
            batch.full = true;
    } while (reader.take(','));
    return reader.take(']');
}

bool read_now(Reader& reader, bool& timed, int64_t& now_ms) {
    if (!is_digit(reader.peek())) return reader.skip();
    Decimal decimal;
    if (!reader.number(decimal)) return false;
    timed = scaled(decimal, 3, now_ms) && now_ms <= kUtcCeilingMs;
    return true;
}

bool read_response(Reader& reader, Batch& batch, bool& timed, int64_t& now_ms) {
    if (!reader.take('{')) return false;
    if (reader.take('}')) return reader.finished();
    do {
        std::string_view key;
        if (!reader.string(key) || !reader.take(':')) return false;
        bool read = false;
        if (key == "now") {
            read = read_now(reader, timed, now_ms);
        } else if (key == "aircraft" && !batch.listed) {
            batch.listed = true;
            read = read_aircraft(reader, batch);
        } else {
            read = reader.skip();
        }
        if (!read) return false;
    } while (reader.take(','));
    return reader.take('}') && reader.finished();
}

}

Status parse_response(const char* json, size_t length, uint32_t& now_utc_s, int32_t& now_ms,
                      Record* out, int capacity, int& count) {
    count = 0;
    now_utc_s = 0;
    now_ms = 0;
    if (json == nullptr || capacity < 0 || (out == nullptr && capacity > 0)) return Status::Invalid;

    Reader reader(std::string_view(json, length));
    Batch batch{out, capacity};
    bool timed = false;
    int64_t answered_ms = 0;
    if (!read_response(reader, batch, timed, answered_ms) || !timed || !batch.listed)
        return Status::Invalid;
    count = batch.count;
    now_utc_s = static_cast<uint32_t>(answered_ms / 1000);
    now_ms = static_cast<int32_t>(answered_ms % 1000);
    return batch.full ? Status::Full : Status::Ok;
}

}
