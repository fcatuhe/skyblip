#ifndef SKYBLIP_CORE_UTIL_JSON_H
#define SKYBLIP_CORE_UTIL_JSON_H

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace skyblip::json {

class Cursor {
   public:
    explicit Cursor(std::string_view text) : text_(text) {}

    bool take(char wanted) {
        skip_space();
        if (at_ >= text_.size() || text_[at_] != wanted) return false;
        at_++;
        return true;
    }

    bool take_null() {
        skip_space();
        if (at_ > text_.size() || text_.size() - at_ < 4 || text_.substr(at_, 4) != "null")
            return false;
        if (at_ + 4 < text_.size() && in_word(text_[at_ + 4])) return false;
        at_ += 4;
        return true;
    }

    bool string(std::string_view& out) {
        if (!take('"')) return false;
        const size_t from = at_;
        for (; at_ < text_.size(); at_++) {
            if (text_[at_] == '"') {
                out = text_.substr(from, at_ - from);
                at_++;
                return true;
            }
            if (text_[at_] == '\\') {
                at_++;
                if (at_ >= text_.size()) return false;
            }
        }
        return false;
    }

    bool number(uint32_t& out) {
        skip_space();
        uint64_t value = 0;
        const size_t from = at_;
        for (; at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9'; at_++) {
            value = value * 10 + static_cast<uint64_t>(text_[at_] - '0');
            if (value > UINT32_MAX) return false;
        }
        out = static_cast<uint32_t>(value);
        return at_ > from && at_ < text_.size();
    }

    bool skip_value() {
        constexpr int kMaxDepth = 64;
        int depth = 0;
        uint64_t objects = 0;
        do {
            skip_space();
            if (at_ >= text_.size()) return false;
            const char next = text_[at_];
            if (next == '"') {
                std::string_view ignored;
                if (!string(ignored)) return false;
            } else if (next == '{' || next == '[') {
                if (depth >= kMaxDepth) return false;
                if (next == '{')
                    objects |= uint64_t{1} << depth;
                else
                    objects &= ~(uint64_t{1} << depth);
                depth++;
                at_++;
            } else if (next == '}' || next == ']') {
                if (depth == 0) return false;
                depth--;
                const bool want_object = ((objects >> depth) & 1u) != 0;
                if ((next == '}') != want_object) return false;
                at_++;
            } else if (depth > 0 && (next == ',' || next == ':')) {
                at_++;
            } else if (!skip_word()) {
                return false;
            }
        } while (depth > 0);
        return true;
    }

   private:
    static bool in_word(char letter) {
        return (letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'z') ||
               letter == 'E' || letter == '-' || letter == '+' || letter == '.';
    }

    bool skip_word() {
        const size_t from = at_;
        while (at_ < text_.size() && in_word(text_[at_])) at_++;
        return at_ > from && at_ < text_.size();
    }

    void skip_space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\n' ||
                                      text_[at_] == '\r' || text_[at_] == '\t'))
            at_++;
    }

    std::string_view text_;
    size_t at_{0};
};

}

#endif
