#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "core/dfu/image.h"
#include "core/dfu/product_check.h"
#include "driver.h"

using namespace skyblip::dfu;
using namespace skyblip::spock_driver;

namespace {

constexpr ImageClass kGo{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
                         0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11};
constexpr ImageClass kBravo{0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
                            0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22};
constexpr size_t kBodyBytes = 300;
constexpr size_t kChunkBytes = 128;

void put_uint16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

void put_tlv(std::vector<uint8_t>& out, uint16_t type, const uint8_t* value, uint16_t bytes) {
    put_uint16(out, type);
    put_uint16(out, bytes);
    out.insert(out.end(), value, value + bytes);
}

void put_tlv(std::vector<uint8_t>& out, uint16_t type, uint8_t fill, uint16_t bytes) {
    const std::vector<uint8_t> value(bytes, fill);
    put_tlv(out, type, value.data(), bytes);
}

std::vector<uint8_t> area(uint16_t magic, const std::vector<uint8_t>& entries) {
    std::vector<uint8_t> out;
    put_uint16(out, magic);
    put_uint16(out, static_cast<uint16_t>(entries.size() + 4));
    out.insert(out.end(), entries.begin(), entries.end());
    return out;
}

std::vector<uint8_t> protected_area(const std::optional<ImageClass>& image_class) {
    std::vector<uint8_t> entries;
    put_tlv(entries, 0x74, 0x5a, 16);
    if (image_class) put_tlv(entries, 0x75, image_class->data(), 16);
    put_tlv(entries, 0xa0, 0x9f, 32);
    put_tlv(entries, 0xa1, 0x01, 1);
    return area(0x6908, entries);
}

std::vector<uint8_t> build_image(const std::optional<ImageClass>& image_class, bool protected_tlvs,
                                 bool bad_length) {
    const std::vector<uint8_t> guarded =
        protected_tlvs ? protected_area(image_class) : std::vector<uint8_t>{};
    std::vector<uint8_t> out(kImageHeaderBytes, 0);
    const uint8_t magic[] = {0x3d, 0xb8, 0xf3, 0x96};
    std::memcpy(out.data(), magic, sizeof(magic));
    out[8] = kImageHeaderBytes;
    out[10] = static_cast<uint8_t>(guarded.size());
    out[11] = static_cast<uint8_t>(guarded.size() >> 8);
    out[12] = static_cast<uint8_t>(kBodyBytes);
    out[13] = static_cast<uint8_t>(kBodyBytes >> 8);
    out.insert(out.end(), kBodyBytes, 0xc3);
    out.insert(out.end(), guarded.begin(), guarded.end());
    std::vector<uint8_t> signature;
    put_tlv(signature, 0x10, 0xaa, 32);
    put_tlv(signature, 0x01, 0xbb, 32);
    put_tlv(signature, 0x22, 0xcc, 72);
    const std::vector<uint8_t> unprotected = area(0x6907, signature);
    out.insert(out.end(), unprotected.begin(), unprotected.end());
    if (bad_length) out.resize(out.size() + 64, 0x5a);
    return out;
}

std::vector<uint8_t> image_for(const std::string& kind) {
    if (kind == "GoodGo") return build_image(kGo, true, false);
    if (kind == "WrongBravo") return build_image(kBravo, true, false);
    if (kind == "Classless") return build_image(std::nullopt, true, false);
    if (kind == "NoProtectedTlv") return build_image(kGo, false, false);
    return build_image(kGo, true, true);
}

}

int main() {
    ProductCheck check;
    std::vector<uint8_t> active = image_for("GoodGo");
    size_t chunk_index = 0;
    bool last_admitted = false;

    return run(
        [&] {
            check = ProductCheck{};
            active = image_for("GoodGo");
            chunk_index = 0;
            last_admitted = false;
        },
        [&](const std::string& action, const std::vector<std::string>& args) {
            if (action == "begin_upload") {
                const std::string kind = args.empty() ? "GoodGo" : args[0];
                const bool has_running = arg_bool(args, 1);
                const std::vector<uint8_t> candidate = image_for(kind);
                const size_t taken = std::min(kChunkBytes, candidate.size());
                const std::optional<ImageClass> running =
                    has_running ? std::optional<ImageClass>(kGo) : std::nullopt;
                last_admitted = check.begin(candidate.data(), taken, candidate.size(), running);
                if (last_admitted) {
                    active = candidate;
                    chunk_index = 1;
                }
            } else if (action == "send_chunk") {
                const size_t offset =
                    std::min(chunk_index * kChunkBytes,
                             active.size() > kChunkBytes ? active.size() - kChunkBytes : size_t{0});
                const size_t taken = std::min(kChunkBytes, active.size() - offset);
                last_admitted = check.admits(offset, active.data() + offset, taken);
                if (chunk_index < 5) chunk_index++;
            }
        },
        [&] { std::printf("{\"last_admitted\":%s}", last_admitted ? "true" : "false"); });
}
