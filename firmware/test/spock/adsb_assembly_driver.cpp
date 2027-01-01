#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "driver.h"
#include "protocols/adsb/assembly.h"
#include "protocols/adsb/message.h"
#include "protocols/adsb/squitter.h"

using namespace skyblip;
using namespace skyblip::spock_driver;
using adsb::AddressQualifier;
using adsb::AirGround;
using adsb::Assembly;
using adsb::Message;
using adsb::Receipt;
using adsb::Reception;
using adsb::Reference;
using adsb::Squitter;
using adsb::Track;

namespace {

constexpr const char* kAddrNames[] = {"a1", "a2"};
constexpr uint32_t kAddresses[] = {0x4CA2B1u, 0x3C6586u};
constexpr uint32_t kTickMs = 100000;
constexpr double kRefLat = 48.0;
constexpr double kRefLon = 8.0;
constexpr double kTargetLat = 48.05;
constexpr double kTargetLon = 8.05;

int addr_index(const std::string& name) {
    for (int i = 0; i < 2; i++)
        if (name == kAddrNames[i]) return i;
    return -1;
}

const char* air_ground_name(AirGround state) {
    switch (state) {
        case AirGround::Unknown: return "Unknown";
        case AirGround::Ground: return "Ground";
        case AirGround::Airborne: return "Airborne";
    }
    return "Unknown";
}

const char* qual_name(AddressQualifier qualifier) {
    return qualifier == AddressQualifier::NonIcao ? "NonIcao" : "Icao";
}

Reference reference() {
    Reference ref{};
    ref.position.latitude_1e7 = static_cast<int32_t>(kRefLat * 1e7);
    ref.position.longitude_1e7 = static_cast<int32_t>(kRefLon * 1e7);
    ref.valid = true;
    return ref;
}

bool decode_and_fold(Assembly& assembly, Squitter frame, uint32_t at_ms, Track& out) {
    adsb::seal(frame.bytes);
    Message message{};
    if (adsb::receive(frame.bytes, adsb::kFrameBytes, Reception{}, message) != wire::Status::Ok)
        return false;
    return assembly.fold(message, at_ms, Receipt{}, reference(), out);
}

void print_holds(const Assembly& assembly, AddressQualifier qualifier) {
    std::printf("{\"a1\":%s,\"a2\":%s}",
                assembly.holds(kAddresses[0], qualifier) ? "true" : "false",
                assembly.holds(kAddresses[1], qualifier) ? "true" : "false");
}

void print_state(const Assembly& assembly, int now_ticks, std::optional<int> own_idx,
                 bool last_folded, std::optional<AddressQualifier> last_qualifier,
                 bool last_position_valid, AirGround last_air_ground) {
    std::printf("{\"now\":%d,\"own\":", now_ticks);
    if (own_idx)
        std::printf("{\"Some\":\"%s\"}", kAddrNames[*own_idx]);
    else
        std::printf("\"None\"");
    std::printf(",\"held_icao\":");
    print_holds(assembly, AddressQualifier::Icao);
    std::printf(",\"held_non_icao\":");
    print_holds(assembly, AddressQualifier::NonIcao);
    std::printf(",\"count\":%d,\"last_folded\":%s,\"last_qualifier\":", assembly.count(),
                last_folded ? "true" : "false");
    if (last_qualifier)
        std::printf("{\"Some\":\"%s\"}", qual_name(*last_qualifier));
    else
        std::printf("\"None\"");
    std::printf(",\"last_position_valid\":%s,\"last_air_ground\":\"%s\"}",
                last_position_valid ? "true" : "false", air_ground_name(last_air_ground));
}

}

int main() {
    Assembly assembly{};
    int now_ticks = 0;
    std::optional<int> own_idx{};
    bool last_folded = false;
    std::optional<AddressQualifier> last_qualifier{};
    bool last_position_valid = false;
    AirGround last_air_ground = AirGround::Unknown;

    return run(
        [&] {
            assembly = Assembly{};
            now_ticks = 0;
            own_idx.reset();
            last_folded = false;
            last_qualifier.reset();
            last_position_valid = false;
            last_air_ground = AirGround::Unknown;
        },
        [&](const std::string& action, const std::vector<std::string>& args) {
            last_folded = false;
            last_qualifier.reset();
            last_position_valid = false;
            last_air_ground = AirGround::Unknown;
            const uint32_t at_ms = static_cast<uint32_t>(now_ticks) * kTickMs;
            if (action == "tick") {
                now_ticks++;
                assembly.age_out(static_cast<uint32_t>(now_ticks) * kTickMs);
            } else if (action == "set_own") {
                const int idx = args.empty() ? -1 : addr_index(args[0]);
                if (idx >= 0) {
                    own_idx = idx;
                    assembly.set_own_address(kAddresses[idx]);
                }
            } else if (action == "clear_own") {
                own_idx.reset();
                assembly.set_own_address(0);
            } else if (action == "fold_id_df17") {
                const int idx = args.empty() ? -1 : addr_index(args[0]);
                const bool airborne = arg_bool(args, 1);
                if (idx >= 0) {
                    Track track{};
                    const uint8_t capability = airborne ? 5 : 4;
                    last_folded = decode_and_fold(
                        assembly, adsb::identification(kAddresses[idx], capability, 4, 1, "TEST1"),
                        at_ms, track);
                    if (last_folded) {
                        last_qualifier = track.address_qualifier;
                        last_position_valid = track.position_valid;
                        last_air_ground = track.air_ground;
                    }
                }
            } else if (action == "fold_id_df18") {
                const int idx = args.empty() ? -1 : addr_index(args[0]);
                const bool non_icao = arg_bool(args, 1);
                if (idx >= 0) {
                    Track track{};
                    const uint8_t cf = non_icao ? 1 : 0;
                    last_folded = decode_and_fold(
                        assembly,
                        adsb::non_transponder(
                            adsb::identification(kAddresses[idx], 0, 4, 1, "PORT1"), cf),
                        at_ms, track);
                    if (last_folded) {
                        last_qualifier = track.address_qualifier;
                        last_position_valid = track.position_valid;
                        last_air_ground = track.air_ground;
                    }
                }
            } else if (action == "fold_pair") {
                const int idx = args.empty() ? -1 : addr_index(args[0]);
                const bool non_icao = arg_bool(args, 1);
                if (idx >= 0) {
                    Track track{};
                    const uint8_t cf = non_icao ? 1 : 0;
                    const bool first =
                        decode_and_fold(assembly,
                                        adsb::non_transponder(
                                            adsb::airborne_position(kAddresses[idx], 0, kTargetLat,
                                                                    kTargetLon, false, 2500),
                                            cf),
                                        at_ms, track);
                    const bool second =
                        decode_and_fold(assembly,
                                        adsb::non_transponder(
                                            adsb::airborne_position(kAddresses[idx], 0, kTargetLat,
                                                                    kTargetLon, true, 2500),
                                            cf),
                                        at_ms, track);
                    last_folded = first && second;
                    if (last_folded) {
                        last_qualifier = track.address_qualifier;
                        last_position_valid = track.position_valid;
                        last_air_ground = track.air_ground;
                    }
                }
            }
        },
        [&] {
            print_state(assembly, now_ticks, own_idx, last_folded, last_qualifier,
                        last_position_valid, last_air_ground);
        });
}
