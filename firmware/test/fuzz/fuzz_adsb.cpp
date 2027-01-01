#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "protocols/adsb/message.h"
#include "protocols/adsb/squitter.h"

using namespace skyblip;

namespace {

constexpr uint8_t kExtendedSquitterHead = 17 << 3;
constexpr uint8_t kNonTransponderHead = 18 << 3;
constexpr uint8_t kSubfieldMask = 0x07;

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    FuzzedDataProvider in(data, size);
    const uint8_t kind = in.ConsumeIntegralInRange<uint8_t>(0, 2);
    uint8_t frame[adsb::kFrameBytes]{};
    in.ConsumeData(frame, sizeof(frame));
    if (kind == 1) {
        frame[0] = static_cast<uint8_t>(kExtendedSquitterHead | (frame[0] & kSubfieldMask));
        adsb::seal(frame);
    } else if (kind == 2) {
        frame[0] = static_cast<uint8_t>(kNonTransponderHead | (frame[0] & kSubfieldMask));
        adsb::seal(frame);
    }

    const std::vector<uint8_t> noise = in.ConsumeRemainingBytes<uint8_t>();
    for (size_t i = 0; i < noise.size() && i < sizeof(frame); i++) frame[i] ^= noise[i];

    const adsb::Screened screened = adsb::screen(frame);
    adsb::Message message;
    const wire::Status status = adsb::receive(frame, sizeof(frame), adsb::Reception{}, message);
    if (status == wire::Status::Ok && !adsb::kept(screened)) std::abort();
    if (screened == adsb::Screened::Parity && status != wire::Status::Crc) std::abort();
    if (screened == adsb::Screened::Format && status != wire::Status::Unsupported) std::abort();

    uint8_t repaired_frame[adsb::kFrameBytes]{};
    std::memcpy(repaired_frame, frame, sizeof(frame));
    const uint8_t repaired = adsb::repair_bits(repaired_frame);
    if (repaired > 0) {
        if (adsb::screen(repaired_frame) != adsb::Screened::Squitter) std::abort();
        (void)adsb::receive(repaired_frame, sizeof(repaired_frame), adsb::Reception{}, message);
    } else if (std::memcmp(repaired_frame, frame, sizeof(frame)) != 0) {
        std::abort();
    }
    return 0;
}
