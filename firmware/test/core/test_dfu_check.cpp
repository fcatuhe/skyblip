#include <cstring>
#include <string>
#include <vector>

#include "core/dfu/image.h"
#include "core/util/sha256.h"
#include "doctest/doctest.h"
#include "test/support/hex_text.h"

using namespace skyblip;

namespace {

std::vector<uint8_t> signed_image() {
    std::vector<uint8_t> image =
        hex_bytes("3db8f3960000000020002c002c01000000000000000100000700000000000000");
    for (int i = 0; i < 300; i++) image.push_back(static_cast<uint8_t>((i * 7 + 3) & 0xff));
    const std::vector<uint8_t> tlvs = hex_bytes(
        "08692c0074001000b6e3b0ae1d5b55ea8007e9e12850d63a7500100046d97790da405396a3547794"
        "56a0946507699600100020008b0aa2e6d5a67ed0034eaf150a99af385b78dbf93e5b6fd9d6af5dd0"
        "f21b7add010020003da9b792d5d27683a76e9d4ab377a115c08204c8e19d31d8b156c946fb06af1b"
        "220046003044022060f7a4a9f0f71ebd9df631a96cb996b9b2c1f68b1f34946bba7d91c731b542f5"
        "02202d990a1d54d9c272ae078ed430db15d152c6d59ea4112b0660faef6230e5abd7");
    image.insert(image.end(), tlvs.begin(), tlvs.end());
    return image;
}

class SlotImage : public dfu::ImageReader {
   public:
    explicit SlotImage(std::vector<uint8_t> bytes, size_t slot_bytes = 0x1000)
        : bytes_(std::move(bytes)) {
        bytes_.resize(slot_bytes, 0xff);
    }

    uint32_t bytes() const override { return static_cast<uint32_t>(bytes_.size()); }

    bool read(uint32_t offset, uint8_t* out, size_t bytes) override {
        if (offset == failing_offset) return false;
        if (offset + bytes > bytes_.size()) return false;
        std::memcpy(out, bytes_.data() + offset, bytes);
        return true;
    }

    std::vector<uint8_t> bytes_;
    uint32_t failing_offset{0xFFFFFFFFu};
};

}

TEST_CASE("dfu check: an image imgtool signed matches its digest, protected TLVs included") {
    SlotImage slot(signed_image());
    CHECK(dfu::check_image(slot) == ports::StagedCheck::Matched);
}

TEST_CASE("dfu check: one byte flipped in the body or in the image class reads as damaged" *
          doctest::test_suite("main")) {
    SlotImage body(signed_image());
    body.bytes_[0x20 + 150] ^= 0x01;
    CHECK(dfu::check_image(body) == ports::StagedCheck::Damaged);

    SlotImage protected_area(signed_image());
    protected_area.bytes_[0x14c + 30] ^= 0x01;
    CHECK(dfu::check_image(protected_area) == ports::StagedCheck::Damaged);
}

TEST_CASE("dfu check: an erased slot or a header past the slot is damaged, a failed read not") {
    SlotImage erased(std::vector<uint8_t>{});
    CHECK(dfu::check_image(erased) == ports::StagedCheck::Damaged);

    SlotImage cramped(signed_image(), 0x150);
    CHECK(dfu::check_image(cramped) == ports::StagedCheck::Damaged);

    SlotImage unreadable(signed_image());
    unreadable.failing_offset = 0;
    CHECK(dfu::check_image(unreadable) == ports::StagedCheck::Unreadable);

    SlotImage body_unreadable(signed_image());
    body_unreadable.failing_offset = 256;
    CHECK(dfu::check_image(body_unreadable) == ports::StagedCheck::Unreadable);
}

TEST_CASE("dfu check: a body size that wraps the TLVs back into the header is damaged") {
    std::vector<uint8_t> image =
        hex_bytes("3db8f396000000000001000040ffffff00000000000100000700000000000000");
    image.resize(0x40, 0);
    const Sha256::Digest digest = Sha256::of(image.data(), image.size());
    image.insert(image.end(), {0x07, 0x69, 0x28, 0x00, 0x10, 0x00, 0x20, 0x00});
    image.insert(image.end(), digest.begin(), digest.end());
    SlotImage slot(image);
    CHECK(dfu::check_image(slot) == ports::StagedCheck::Damaged);
}

TEST_CASE("dfu check: an image with no SHA-256 TLV is undigested") {
    std::vector<uint8_t> image = signed_image();
    image[0x178 + 4] = 0x11;
    SlotImage slot(image);
    CHECK(dfu::check_image(slot) == ports::StagedCheck::Undigested);
}

TEST_CASE("dfu check: an unhashed protected TLV area ahead of the digest is not matched") {
    std::vector<uint8_t> image = signed_image();
    image[10] = 0;
    image[11] = 0;
    const Sha256::Digest unhashed_protected = Sha256::of(image.data(), 0x14c);
    std::memcpy(image.data() + 0x178 + 8, unhashed_protected.data(), unhashed_protected.size());
    SlotImage slot(image);
    CHECK(dfu::check_image(slot) == ports::StagedCheck::Undigested);
}
