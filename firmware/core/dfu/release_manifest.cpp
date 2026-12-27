#include "core/dfu/release_manifest.h"

#include <cstring>
#include <string_view>

#include "core/dfu/update.h"
#include "core/util/json.h"

namespace skyblip::dfu {

namespace {

constexpr size_t kVersionBytes = 24;

bool enter_member(json::Cursor& cursor, std::string_view name) {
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
    out[text.size()] = '\0';
    return true;
}

bool read_entry(json::Cursor& cursor, ReleaseEntry& out) {
    bool version = false, size = false, digest = false, url = false;
    if (!cursor.take('{')) return false;
    do {
        std::string_view key;
        std::string_view value;
        if (!cursor.string(key) || !cursor.take(':')) return false;
        if (key == "version") {
            if (version || !cursor.string(value) || !read_version(value, out)) return false;
            version = true;
        } else if (key == "size") {
            if (size || !cursor.number(out.manifest.image_bytes) || out.manifest.image_bytes == 0)
                return false;
            size = true;
        } else if (key == "sha256") {
            if (digest || !cursor.string(value) || !read_digest(value, out.manifest.image_sha256))
                return false;
            digest = true;
        } else if (key == "url") {
            if (url || !cursor.string(value) || !read_url(value, out.url)) return false;
            url = true;
        } else if (!cursor.skip_value()) {
            return false;
        }
    } while (cursor.take(','));
    return cursor.take('}') && version && size && digest && url;
}

}

Status parse_release_manifest(const char* text, size_t bytes, ReleaseTrack track,
                              ReleaseEntry& out) {
    if (text == nullptr) return Status::Invalid;
    json::Cursor cursor(std::string_view(text, bytes));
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
