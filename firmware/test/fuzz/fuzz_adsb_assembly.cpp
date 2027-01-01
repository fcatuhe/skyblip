#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "core/events/stamp.h"
#include "core/model/aircraft.h"
#include "core/protocol/adsb_observation.h"
#include "protocols/adsb/assembly.h"
#include "protocols/adsb/message.h"
#include "protocols/adsb/squitter.h"
#include "protocols/adsl/packet.h"

using namespace skyblip;

namespace {

constexpr uint8_t kExtendedSquitterHead = 17 << 3;
constexpr uint8_t kNonTransponderHead = 18 << 3;
constexpr uint8_t kCapabilityMask = 0x07;
constexpr uint8_t kCrowdAddressHigh = 0x40;
constexpr int32_t kQuarterTurn1e7 = 900000000;
constexpr size_t kStepBytes = adsb::kFrameBytes + sizeof(uint16_t) + 1;

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    FuzzedDataProvider in(data, size);
    adsb::Reference reference;
    reference.valid = in.ConsumeBool();
    reference.position.latitude_1e7 =
        in.ConsumeIntegralInRange<int32_t>(-kQuarterTurn1e7, kQuarterTurn1e7);
    reference.position.longitude_1e7 = in.ConsumeIntegralInRange<int32_t>(-1800000000, 1799999999);
    const uint32_t own_address =
        (uint32_t{kCrowdAddressHigh} << 16) | in.ConsumeIntegral<uint8_t>();
    adsb::Assembly assembly;
    assembly.set_own_address(own_address);
    uint32_t at_ms = in.ConsumeIntegral<uint32_t>();
    uint32_t lost = 0;

    while (in.remaining_bytes() >= kStepBytes) {
        at_ms += in.ConsumeIntegral<uint16_t>();
        const uint8_t format_pick = in.ConsumeIntegralInRange<uint8_t>(0, 2);
        assembly.age_out(at_ms);
        uint8_t frame[adsb::kFrameBytes]{};
        in.ConsumeData(frame, sizeof(frame));
        if (format_pick == 0)
            frame[0] = static_cast<uint8_t>(kExtendedSquitterHead | (frame[0] & kCapabilityMask));
        else if (format_pick == 1)
            frame[0] = kNonTransponderHead;
        else
            frame[0] = static_cast<uint8_t>(kNonTransponderHead | 1u);
        frame[1] = kCrowdAddressHigh;
        frame[2] = 0;
        adsb::seal(frame);

        adsb::Message message;
        if (adsb::receive(frame, sizeof(frame), adsb::Reception{}, message) != wire::Status::Ok)
            continue;
        model::AircraftObservation observation;
        const bool folded =
            protocol::adsb_fold(assembly, message, at_ms, events::Stamp{}, reference, observation);
        if (folded && message.address_qualifier == adsb::AddressQualifier::Icao &&
            message.address == own_address)
            std::abort();
        if (folded) {
            const uint8_t expected_table =
                message.address_qualifier == adsb::AddressQualifier::NonIcao
                    ? adsl::kAddressTableRandom
                    : adsl::kAddressTableIcao;
            if (observation.address_mapping_table != expected_table) std::abort();
        }
        if (folded && observation.position_valid &&
            (observation.latitude_1e7 > kQuarterTurn1e7 ||
             observation.latitude_1e7 < -kQuarterTurn1e7))
            std::abort();
        const uint32_t lost_now = assembly.evictions() + assembly.refusals();
        if (lost_now < lost || assembly.count() > adsb::Assembly::kMaxAircraft) std::abort();
        lost = lost_now;
    }
    return 0;
}
