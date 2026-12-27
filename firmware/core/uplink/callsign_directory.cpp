#include "core/uplink/callsign_directory.h"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "core/protocol/callsign.h"
#include "core/util/format.h"
#include "core/util/json.h"

namespace skyblip::uplink {

namespace {

constexpr char kCallsignsPathPrefix[] = "/briefing/skypost/callsigns?ids=";
constexpr size_t kPackedHexDigits = 8;

bool parse_hex_id(std::string_view text, uint32_t& out) {
    if (text.size() != kPackedHexDigits) return false;
    uint32_t value = 0;
    for (const char c : text) {
        uint32_t digit = 0;
        if (c >= '0' && c <= '9') {
            digit = static_cast<uint32_t>(c - '0');
        } else if (c >= 'A' && c <= 'F') {
            digit = static_cast<uint32_t>(c - 'A') + 10;
        } else if (c >= 'a' && c <= 'f') {
            digit = static_cast<uint32_t>(c - 'a') + 10;
        } else {
            return false;
        }
        value = (value << 4) | digit;
    }
    out = value;
    return true;
}

bool valid_callsign(std::string_view text) {
    return !text.empty() && text.size() <= ports::CallsignEntry::kTextBytes &&
           std::all_of(text.begin(), text.end(), protocol::is_callsign_character);
}

}

size_t format_callsigns_path(char* out, size_t capacity, const uint32_t* packed_ids, size_t count) {
    if (packed_ids == nullptr || count == 0 || count > kCallsignQueryMaxIds) return 0;
    char buffer[kCallsignsPathBytes];
    int at = format_string(buffer, kCallsignsPathPrefix);
    for (size_t i = 0; i < count; i++) {
        if (i > 0) buffer[at++] = ',';
        at += format_hex(buffer + at, packed_ids[i], kPackedHexDigits);
    }
    buffer[at] = '\0';
    const size_t bytes = static_cast<size_t>(at);
    if (capacity <= bytes) return 0;
    std::memcpy(out, buffer, bytes + 1);
    return bytes;
}

Status parse_callsigns_response(const char* text, size_t bytes, ports::CallsignEntry* out,
                                size_t capacity, size_t& out_count) {
    out_count = 0;
    if (text == nullptr) return Status::Invalid;
    json::Cursor cursor{std::string_view(text, bytes)};
    if (!cursor.take('{')) return Status::Invalid;
    if (cursor.take('}')) return Status::Ok;

    for (;;) {
        std::string_view key;
        std::string_view value;
        if (!cursor.string(key) || !cursor.take(':') || !cursor.string(value))
            return Status::Invalid;
        uint32_t packed_id = 0;
        if (parse_hex_id(key, packed_id) && valid_callsign(value) && out_count < capacity) {
            ports::CallsignEntry entry{};
            entry.packed_id = packed_id;
            std::memcpy(entry.callsign, value.data(), value.size());
            entry.callsign[value.size()] = '\0';
            out[out_count++] = entry;
        }
        if (cursor.take('}')) return Status::Ok;
        if (!cursor.take(',')) return Status::Invalid;
    }
}

}
