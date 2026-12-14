#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/events/link.h"
#include "products/common/prompt_answer.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

constexpr ports::Capabilities kNoGlass =
    static_cast<ports::Capabilities>(static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
                                     ~static_cast<uint32_t>(ports::Capability::Display));

constexpr uint16_t kFirstApp = 1;
constexpr uint16_t kSecondApp = 2;
constexpr uint32_t kGroundSeconds = 1;
constexpr uint32_t kWriteGapMs = 100;
constexpr int kMaxActions = 16;
constexpr size_t kWriteHeadBytes = 3;

constexpr int32_t kTaxiMmS = 0;
constexpr int32_t kCruiseMmS = 50000;
constexpr int32_t kFieldAltitudeM = 300;
constexpr int32_t kCruiseAltitudeM = 800;
constexpr uint32_t kTaxiOutSeconds = 20;
constexpr uint32_t kFlightSeconds = 80;
constexpr uint32_t kTaxiInSeconds = 40;

const std::vector<uint8_t>& logbook() {
    static const std::vector<uint8_t> image = [] {
        Rig flight(kNoGlass);
        if (flight.setup() != Status::Ok) __builtin_trap();
        flight.seconds(kTaxiOutSeconds, kTaxiMmS, kFieldAltitudeM);
        flight.seconds(kFlightSeconds, kCruiseMmS, kCruiseAltitudeM);
        flight.seconds(kTaxiInSeconds, kTaxiMmS, kFieldAltitudeM);
        return flight.platform.log_flash().bytes();
    }();
    return image;
}

void write(Rig& rig, uint16_t session_id, events::Endpoint endpoint, const uint8_t* bytes,
           size_t byte_count) {
    events::RxFrame frame{};
    if (byte_count > frame.data.size()) return;
    frame.session_id = session_id;
    frame.endpoint = endpoint;
    frame.bytes = static_cast<uint16_t>(byte_count);
    std::memcpy(frame.data.data(), bytes, byte_count);
    rig.platform.link().push_rx(frame);
}

void confirm_on_device(Rig& rig) {
    rig.run_for(common::PromptAnswer::kAnswerSettleMs);
    rig.press();
}

size_t act(Rig& rig, const uint8_t* input, size_t left) {
    const uint8_t action = input[0];
    if (action == 'P') {
        confirm_on_device(rig);
        return 1;
    }
    if (left < kWriteHeadBytes) return left;
    const size_t declared = static_cast<size_t>(input[1] | (input[2] << 8));
    const size_t frame_bytes =
        declared < left - kWriteHeadBytes ? declared : left - kWriteHeadBytes;
    const uint8_t* frame = input + kWriteHeadBytes;
    switch (action) {
        case 'C': write(rig, kFirstApp, events::Endpoint::Config, frame, frame_bytes); break;
        case 'c': write(rig, kSecondApp, events::Endpoint::Config, frame, frame_bytes); break;
        case 'L': write(rig, kFirstApp, events::Endpoint::Log, frame, frame_bytes); break;
        case 'l': write(rig, kSecondApp, events::Endpoint::Log, frame, frame_bytes); break;
        default: return 1;
    }
    rig.run_for(kWriteGapMs);
    return kWriteHeadBytes + frame_bytes;
}

bool has_log_action(const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; i++) {
        if (data[i] == 'L' || data[i] == 'l') return true;
    }
    return false;
}

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Rig rig(kNoGlass);
    if (has_log_action(data, size)) rig.platform.log_flash().restore(logbook());
    if (rig.setup() != Status::Ok) __builtin_trap();
    rig.utc_offset_s = kTaxiOutSeconds + kFlightSeconds + kTaxiInSeconds;
    rig.seconds(kGroundSeconds, kTaxiMmS, kFieldAltitudeM);
    rig.raise_link(kFirstApp);
    rig.raise_link(kSecondApp);

    size_t at = 0;
    for (int action = 0; action < kMaxActions && at < size; action++) {
        at += act(rig, data + at, size - at);
    }
    return 0;
}
