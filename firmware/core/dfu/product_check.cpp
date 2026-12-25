#include "core/dfu/product_check.h"

#include <algorithm>
#include <cstring>

namespace skyblip::dfu {

bool ProductCheck::begin(const uint8_t* chunk, size_t bytes, size_t upload_bytes,
                         const std::optional<ImageClass>& running) {
    ProductCheck upload;
    ImageHeader header;
    if (running && read_header(chunk, bytes, header) &&
        header.protected_tlv_bytes >= kTlvInfoBytes &&
        header.protected_tlv_bytes <= kProtectedAreaBytes &&
        uint64_t{header.unprotected_tlv_offset()} + kTlvInfoBytes <= upload_bytes) {
        upload.expected_ = running;
        upload.header_ = header;
        upload.upload_bytes_ = upload_bytes;
        upload.area_offset_ = header.tlv_offset();
        upload.area_bytes_ = header.protected_tlv_bytes + kTlvInfoBytes;
    }
    if (!upload.admits(0, chunk, bytes)) return false;
    *this = upload;
    return true;
}

bool ProductCheck::admits(size_t offset, const uint8_t* chunk, size_t bytes) {
    if (!expected_ || refused_) return false;
    if (verified_) return true;
    if ((bytes > 0 && chunk == nullptr) || bytes > SIZE_MAX - offset) return false;
    const size_t area_end = area_offset_ + area_bytes_;
    const size_t chunk_end = offset + bytes;
    const size_t from = std::max(offset, area_offset_);
    const size_t to = std::min(chunk_end, area_end);
    if (from < to) std::memcpy(area_ + (from - area_offset_), chunk + (from - offset), to - from);
    if (chunk_end < area_end) return true;
    verified_ = verify();
    refused_ = !verified_;
    return verified_;
}

bool ProductCheck::verify() const {
    ImageClass incoming;
    const std::optional<uint32_t> end =
        image_end(header_, area_ + header_.protected_tlv_bytes, kTlvInfoBytes);
    return expected_ && find_image_class(area_, header_.protected_tlv_bytes, incoming) &&
           incoming == *expected_ && end == upload_bytes_;
}

std::optional<ImageClass> running_image_class(ports::Dfu& dfu) {
    const uint32_t slot_bytes = dfu.running_slot_bytes();
    if (slot_bytes < kImageHeaderBytes) return std::nullopt;
    uint8_t raw_header[kImageHeaderBytes];
    ImageHeader header{};
    if (!dfu.read_running_slot(0, raw_header, sizeof(raw_header)) ||
        !read_header(raw_header, sizeof(raw_header), header))
        return std::nullopt;
    if (header.protected_tlv_bytes < kTlvInfoBytes ||
        header.protected_tlv_bytes > ProductCheck::kProtectedAreaBytes ||
        uint64_t{header.tlv_offset()} + header.protected_tlv_bytes > slot_bytes)
        return std::nullopt;
    uint8_t tlvs[ProductCheck::kProtectedAreaBytes];
    if (!dfu.read_running_slot(header.tlv_offset(), tlvs, header.protected_tlv_bytes))
        return std::nullopt;
    ImageClass found{};
    if (!find_image_class(tlvs, header.protected_tlv_bytes, found)) return std::nullopt;
    return found;
}

}
