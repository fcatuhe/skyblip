#include <cstdio>
#include <string>
#include <vector>

#include "core/comms/peer_ownship.h"
#include "driver.h"

using namespace skyblip;
using namespace skyblip::comms;
using namespace skyblip::spock_driver;

namespace {

constexpr uint32_t kBaseMs = 10000;
constexpr uint32_t kTickMs = 1000;
constexpr uint32_t kBaseUtcS = 1798800000u;

const char* source_name(OwnshipSource source) {
    switch (source) {
        case OwnshipSource::Own: return "Own";
        case OwnshipSource::Peer: return "Peer";
        case OwnshipSource::None:
        default: return "None";
    }
}

model::Ownship make_own(bool fix, bool utc, uint32_t now_ms, int now_ticks) {
    model::Ownship own{};
    own.fix_valid = fix;
    own.utc_valid = utc;
    own.utc_s = utc ? kBaseUtcS + static_cast<uint32_t>(now_ticks) : 0;
    own.fix_at_ms = now_ms;
    if (fix) {
        own.latitude_1e7 = 485000000;
        own.longitude_1e7 = 85000000;
        own.altitude_hae_valid = true;
        own.altitude_hae_mm = 1000000;
        own.altitude_msl_mm = 950000;
    }
    return own;
}

PeerHealth make_health_with_fix(int age_s, bool with_utc, bool utc_from_go, bool legacy,
                                int now_ticks) {
    PeerHealth health{};
    health.boot_epoch = 1;
    health.listening = true;
    health.paired = true;
    health.utc_valid = with_utc || legacy;
    if (health.utc_valid) health.utc_source = utc_from_go ? UtcSource::Go : UtcSource::Own;
    BravoPosition pos{};
    pos.latitude_1e7 = 486000000;
    pos.longitude_1e7 = 86000000;
    pos.age_ms = static_cast<uint16_t>(age_s * static_cast<int>(kTickMs));
    pos.altitude_m = 1100;
    pos.altitude_msl_m = 1050;
    if (with_utc && !legacy) pos.utc_s = kBaseUtcS + static_cast<uint32_t>(now_ticks - age_s);
    health.position = pos;
    return health;
}

}

int main() {
    PeerOwnship peer_own;
    int now_ticks = 0;
    bool own_fix = false;
    bool own_utc = false;

    return run(
        [&] {
            peer_own = PeerOwnship{};
            now_ticks = 0;
            own_fix = false;
            own_utc = false;
        },
        [&](const std::string& action, const std::vector<std::string>& args) {
            const uint32_t now_ms = kBaseMs + static_cast<uint32_t>(now_ticks) * kTickMs;
            if (action == "tick") {
                now_ticks++;
            } else if (action == "set_own") {
                own_fix = arg_bool(args, 0);
                own_utc = arg_bool(args, 1);
            } else if (action == "hear_bravo_fix") {
                const int age = arg_int(args, 0);
                const bool with_utc = arg_bool(args, 1);
                const bool utc_from_go = arg_bool(args, 2);
                peer_own.observe(make_health_with_fix(age, with_utc, utc_from_go, false, now_ticks),
                                 now_ms);
            } else if (action == "hear_bravo_legacy_fix") {
                const int age = arg_int(args, 0);
                peer_own.observe(make_health_with_fix(age, false, false, true, now_ticks), now_ms);
            } else if (action == "hear_bravo_no_fix") {
                PeerHealth health{};
                health.boot_epoch = 1;
                health.listening = true;
                health.paired = true;
                health.utc_valid = arg_bool(args, 0);
                if (health.utc_valid)
                    health.utc_source = arg_bool(args, 1) ? UtcSource::Go : UtcSource::Own;
                peer_own.observe(health, now_ms);
            } else if (action == "clear_peer") {
                peer_own.clear();
            }
        },
        [&] {
            const uint32_t now_ms = kBaseMs + static_cast<uint32_t>(now_ticks) * kTickMs;
            const model::Ownship own = make_own(own_fix, own_utc, now_ms, now_ticks);
            const ResolvedOwnship resolved = peer_own.resolve(own, now_ms);
            const bool peer_utc = peer_own.utc_reference(now_ms).has_value();
            std::printf(
                "{\"now\":%d,\"own_fix\":%s,\"own_utc\":%s,\"source\":\"%s\","
                "\"resolved_fix\":%s,\"resolved_utc\":%s,\"peer_utc_available\":%s}",
                now_ticks, own.fix_valid ? "true" : "false", own.utc_valid ? "true" : "false",
                source_name(resolved.source), resolved.own.fix_valid ? "true" : "false",
                resolved.own.utc_valid ? "true" : "false", peer_utc ? "true" : "false");
        });
}
