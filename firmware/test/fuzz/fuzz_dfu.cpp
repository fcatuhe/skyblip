#include <fuzzer/FuzzedDataProvider.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "core/comms/install_trust.h"
#include "core/dfu/bootloader_keys.h"
#include "core/dfu/image.h"
#include "core/dfu/install_report.h"
#include "core/dfu/product_check.h"
#include "core/dfu/update.h"

using namespace skyblip;

namespace {

constexpr uint8_t kHeaderMagic[] = {0x3d, 0xb8, 0xf3, 0x96};
constexpr dfu::ImageClass kRunningClass{0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
                                        0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x00};

class SliceReader : public dfu::ImageReader {
   public:
    SliceReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    uint32_t bytes() const override { return static_cast<uint32_t>(size_); }

    bool read(uint32_t offset, uint8_t* out, size_t bytes) override {
        if (offset > size_ || bytes > size_ - offset) return false;
        if (bytes > 0) std::memcpy(out, data_ + offset, bytes);
        return true;
    }

   private:
    const uint8_t* data_;
    size_t size_;
};

void fuzz_image_and_tlvs(const uint8_t* data, size_t size) {
    dfu::ImageHeader header;
    if (dfu::read_header(data, size, header)) {
        if (header.header_bytes < dfu::kImageHeaderBytes ||
            header.tlv_offset() > header.unprotected_tlv_offset())
            std::abort();
        if (size > dfu::kImageHeaderBytes) {
            const std::optional<uint32_t> end = dfu::image_end(
                header, data + dfu::kImageHeaderBytes, size - dfu::kImageHeaderBytes);
            if (end && uint64_t{header.unprotected_tlv_offset()} + dfu::kTlvInfoBytes > *end)
                std::abort();
        }
        if (header.unprotected_tlv_offset() < size) {
            const std::optional<uint32_t> end =
                dfu::image_end(header, data + header.unprotected_tlv_offset(),
                               size - header.unprotected_tlv_offset());
            if (end && uint64_t{header.unprotected_tlv_offset()} + dfu::kTlvInfoBytes > *end)
                std::abort();
        }
    }

    ports::SigningKeyHash key{};
    (void)dfu::find_key_hash(data, size, key);
    dfu::ImageClass image_class{};
    (void)dfu::find_image_class(data, size, image_class);
    Sha256::Digest digest{};
    (void)dfu::find_image_digest(data, size, digest);

    SliceReader reader(data, size);
    (void)dfu::check_image(reader);

    ports::BootloaderKeys bootloader_keys;
    if (dfu::find_bootloader_keys(reader, bootloader_keys) &&
        bootloader_keys.count > ports::BootloaderKeys::kCapacity)
        std::abort();
}

void fuzz_product_check(const std::vector<uint8_t>& image, size_t upload_bytes,
                        const std::vector<uint8_t>& chunk_plan, bool with_running) {
    dfu::ProductCheck check;
    const std::optional<dfu::ImageClass> running =
        with_running ? std::optional<dfu::ImageClass>(kRunningClass) : std::nullopt;
    size_t offset = 0;
    bool refused = false;
    for (size_t step = 0; step < chunk_plan.size() && offset < image.size(); step++) {
        const size_t want = static_cast<size_t>(chunk_plan[step]) + 1;
        const size_t take = std::min(want, image.size() - offset);
        const bool ok = offset == 0 ? check.begin(image.data(), take, upload_bytes, running)
                                    : check.admits(offset, image.data() + offset, take);
        if (refused && ok) std::abort();
        if (!ok) refused = true;
        offset += take;
    }
    if (offset < image.size()) {
        const size_t left = image.size() - offset;
        const bool ok = offset == 0 ? check.begin(image.data(), left, upload_bytes, running)
                                    : check.admits(offset, image.data() + offset, left);
        if (refused && ok) std::abort();
    }
}

void fuzz_blobs_and_version(FuzzedDataProvider& in, const uint8_t* data, size_t size) {
    dfu::UpdateRecord record;
    if (dfu::from_blob(data, size, record)) {
        uint8_t roundtrip[dfu::kUpdateRecordBytes];
        const size_t written = dfu::to_blob(record, roundtrip, sizeof(roundtrip));
        if (written != size || std::memcmp(roundtrip, data, size) != 0) std::abort();
    }

    dfu::InstallReport report;
    if (dfu::from_blob(data, size, report)) {
        uint8_t roundtrip[dfu::kInstallReportBytes];
        const size_t written = dfu::to_blob(report, roundtrip, sizeof(roundtrip));
        if (written != size || std::memcmp(roundtrip, data, size) != 0) std::abort();
    }

    (void)comms::read_install_trust_record(ConstByteSpan(data, size));

    const uint32_t end = in.ConsumeIntegral<uint32_t>();
    const uint32_t slot = in.ConsumeIntegral<uint32_t>();
    const std::optional<uint32_t> page = comms::install_trust_page(end, slot);
    if (page && (*page < end || uint64_t{*page} + 2 * comms::kInstallTrustPageBytes > slot))
        std::abort();

    const std::string version_text = in.ConsumeRandomLengthString(20);
    ports::ImageVersion version;
    if (dfu::parse_version(version_text.c_str(), version)) {
        char formatted[dfu::kVersionTextBytes];
        const int written = dfu::format_version(version, formatted, sizeof(formatted));
        ports::ImageVersion again;
        if (written <= 0 || !dfu::parse_version(formatted, again) || again != version) std::abort();
    }
}

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzz_image_and_tlvs(data, size);

    FuzzedDataProvider in(data, size);
    const bool seal_magic = in.ConsumeBool();
    const bool with_running = in.ConsumeBool();
    const bool exact_upload = in.ConsumeBool();
    const uint32_t declared_upload = in.ConsumeIntegral<uint32_t>();
    const std::vector<uint8_t> chunk_plan = in.ConsumeBytes<uint8_t>(8);
    fuzz_blobs_and_version(in, data, size);

    std::vector<uint8_t> image = in.ConsumeRemainingBytes<uint8_t>();
    if (seal_magic && image.size() >= sizeof(kHeaderMagic))
        std::memcpy(image.data(), kHeaderMagic, sizeof(kHeaderMagic));

    fuzz_image_and_tlvs(image.data(), image.size());
    const size_t upload_bytes = exact_upload ? image.size() : static_cast<size_t>(declared_upload);
    fuzz_product_check(image, upload_bytes, chunk_plan, with_running);
    return 0;
}
