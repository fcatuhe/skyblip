#include "core/dfu/release_manifest.h"

#include <cstring>
#include <string_view>

#include "core/dfu/update.h"

namespace skyblip::dfu {

namespace {

constexpr size_t kVersionBytes = 24;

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
        if (text_.substr(at_, 4) != "null") return false;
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
            if (text_[at_] == '\\') at_++;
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
        int depth = 0;
        do {
            skip_space();
            if (at_ >= text_.size()) return false;
            const char next = text_[at_];
            if (next == '"') {
                std::string_view ignored;
                if (!string(ignored)) return false;
            } else if (next == '{' || next == '[') {
                depth++;
                at_++;
            } else if (next == '}' || next == ']') {
                if (depth == 0) return false;
                depth--;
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

bool enter_member(Cursor& cursor, std::string_view name) {
    if (!cursor.take('{')) return false;
    for (;;) {
        std::string_view key;
        if (!cursor.string(key) || !cursor.take(':')) return false;
        if (key == name) return true;
        if (!cursor.skip_value() || !cursor.take(',')) return false;
    }
}

int nibble(char digit) {
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    return -1;
}

bool read_digest(std::string_view hex,
                 std::array<uint8_t, ports::UpdateManifest::kDigestBytes>& out) {
    if (hex.size() != 2 * out.size()) return false;
    for (size_t i = 0; i < out.size(); i++) {
        const int high = nibble(hex[2 * i]);
        const int low = nibble(hex[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        out[i] = static_cast<uint8_t>(high << 4 | low);
    }
    return true;
}

bool read_version(std::string_view text, ReleaseEntry& out) {
    char version[kVersionBytes]{};
    constexpr std::string_view kNoBuild = "+0";
    if (text.empty() || text.size() + kNoBuild.size() >= sizeof(version)) return false;
    std::memcpy(version, text.data(), text.size());
    out.build_known = text.find('+') != std::string_view::npos;
    if (!out.build_known) std::memcpy(version + text.size(), kNoBuild.data(), kNoBuild.size());
    return parse_version(version, out.manifest.version);
}

bool read_url(std::string_view text, char (&out)[ReleaseEntry::kUrlBytes]) {
    if (text.empty() || text.size() >= sizeof(out)) return false;
    for (const char letter : text)
        if (letter <= ' ' || letter > '~' || letter == '\\') return false;
    std::memcpy(out, text.data(), text.size());
    return true;
}

bool read_entry(Cursor& cursor, ReleaseEntry& out) {
    bool version = false, size = false, digest = false, url = false;
    if (!cursor.take('{')) return false;
    do {
        std::string_view key;
        std::string_view value;
        if (!cursor.string(key) || !cursor.take(':')) return false;
        if (key == "version") {
            version = cursor.string(value) && read_version(value, out);
            if (!version) return false;
        } else if (key == "size") {
            size = cursor.number(out.manifest.image_bytes) && out.manifest.image_bytes > 0;
            if (!size) return false;
        } else if (key == "sha256") {
            digest = cursor.string(value) && read_digest(value, out.manifest.image_sha256);
            if (!digest) return false;
        } else if (key == "url") {
            url = cursor.string(value) && read_url(value, out.url);
            if (!url) return false;
        } else if (!cursor.skip_value()) {
            return false;
        }
    } while (cursor.take(','));
    return cursor.take('}') && version && size && digest && url;
}

}

Status parse_release_manifest(const char* text, size_t bytes, ReleaseTrack track,
                              ReleaseEntry& out) {
    Cursor cursor(std::string_view(text, bytes));
    if (!enter_member(cursor, "latest")) return Status::Invalid;
    if (!enter_member(cursor, track == ReleaseTrack::Production ? "production" : "development"))
        return Status::Invalid;
    if (cursor.take_null()) return Status::NotFound;
    ReleaseEntry entry{};
    if (!read_entry(cursor, entry)) return Status::Invalid;
    out = entry;
    return Status::Ok;
}

}
