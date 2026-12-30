#include <cstdio>
#include <string>
#include <vector>

#include "core/comms/link_sessions.h"
#include "driver.h"

using namespace skyblip;
using namespace skyblip::spock_driver;
using comms::LinkSessions;
using events::BluetoothAddress;

namespace {

constexpr const char* kCentralNames[] = {"p1", "p2", "p3", "go1"};
constexpr BluetoothAddress kCentrals[] = {
    {1, {0x01, 0x00, 0x00, 0x00, 0x00, 0x01}},
    {1, {0x01, 0x00, 0x00, 0x00, 0x00, 0x02}},
    {1, {0x01, 0x00, 0x00, 0x00, 0x00, 0x03}},
    {1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0xD7}},
};

int central_index(const std::string& name) {
    for (int i = 0; i < 4; i++)
        if (name == kCentralNames[i]) return i;
    return -1;
}

const char* central_name(const BluetoothAddress& addr) {
    for (int i = 0; i < 4; i++)
        if (addr == kCentrals[i]) return kCentralNames[i];
    return nullptr;
}

constexpr uint16_t kBleSids[] = {1, 2, 3, 5};

uint16_t ble_sid(int model_sid) {
    return (model_sid >= 1 && model_sid <= 4) ? kBleSids[model_sid - 1] : 0;
}

void print_state(const LinkSessions& sessions) {
    std::printf("{\"slots\":[");
    for (int i = 1; i <= 4; i++) {
        const uint16_t sid = ble_sid(i);
        if (i > 1) std::printf(",");
        std::printf("[%d,", i);
        if (!sessions.up(sid)) {
            std::printf("\"None\"");
        } else {
            BluetoothAddress addr{};
            const uint32_t conn = sessions.connection(sid);
            const bool ok = sessions.central({sid, conn}, addr);
            const char* name = ok ? central_name(addr) : nullptr;
            if (name != nullptr)
                std::printf("{\"Some\":\"%s\"}", name);
            else
                std::printf("\"None\"");
        }
        std::printf("]");
    }
    std::printf("],\"peer_reserved\":%s", sessions.peer_reserved() ? "true" : "false");
    std::printf(",\"count\":%d", sessions.count());
    std::printf(",\"phones\":%d", sessions.phones());
    std::printf(",\"phone_ceiling\":%d", sessions.phone_ceiling());
    std::printf(",\"admits\":%s", sessions.admits() ? "true" : "false");
    std::printf(",\"admits_map\":[");
    for (int i = 0; i < 4; i++) {
        if (i > 0) std::printf(",");
        std::printf("[\"%s\",%s]", kCentralNames[i],
                    sessions.admits(kCentrals[i]) ? "true" : "false");
    }
    std::printf("]}");
}

}

int main() {
    LinkSessions sessions;
    return run([&] { sessions = LinkSessions{}; },
               [&](const std::string& action, const std::vector<std::string>& args) {
                   if (action == "connected") {
                       const uint16_t sid = ble_sid(arg_int(args, 0));
                       const int idx = args.size() > 1 ? central_index(args[1]) : -1;
                       if (idx >= 0) (void)sessions.connected(sid, 244, kCentrals[idx]);
                   } else if (action == "disconnected") {
                       sessions.disconnected(ble_sid(arg_int(args, 0)));
                   } else if (action == "reserve_peer") {
                       (void)sessions.reserve_peer(arg_bool(args, 0));
                   } else if (action == "reserve_peer_for") {
                       const int idx = args.empty() ? -1 : central_index(args[0]);
                       if (idx >= 0) (void)sessions.reserve_peer_for(kCentrals[idx]);
                   }
               },
               [&] { print_state(sessions); });
}
