#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "driver.h"
#include "products/skyblip_bravo/pairing.h"

using namespace skyblip;
using namespace skyblip::spock_driver;
using bravo::Heard;
using bravo::Pairing;
using bravo::PeerPin;
using events::BluetoothAddress;

namespace {

constexpr const char* kGoNames[] = {"g1", "g2"};
constexpr BluetoothAddress kGos[] = {
    {1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0x01}},
    {1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0x02}},
};
constexpr uint32_t kTickMs = 15000;

int go_index(const std::string& name) {
    for (int i = 0; i < 2; i++)
        if (name == kGoNames[i]) return i;
    return -1;
}

const char* go_name(const BluetoothAddress& addr) {
    for (int i = 0; i < 2; i++)
        if (addr == kGos[i]) return kGoNames[i];
    return nullptr;
}

const char* heard_name(Heard heard) {
    switch (heard) {
        case Heard::Pinned: return "Pinned";
        case Heard::Committed: return "Committed";
        case Heard::Unpinned: return "Unpinned";
        case Heard::Asking: return "Asking";
        case Heard::Stranger: return "Stranger";
        case Heard::Awaited: return "Awaited";
    }
    return "Asking";
}

void print_opt_go(const std::optional<BluetoothAddress>& opt) {
    if (!opt) {
        std::printf("\"None\"");
    } else {
        const char* name = go_name(*opt);
        if (name != nullptr)
            std::printf("{\"Some\":\"%s\"}", name);
        else
            std::printf("\"None\"");
    }
}

void print_state(const PeerPin& pin, const Pairing& pairing, int now_ticks,
                 std::optional<Heard> last_heard, bool last_ok) {
    std::printf("{\"pinned\":");
    if (pin.pinned)
        print_opt_go(bravo::address_of(pin));
    else
        std::printf("\"None\"");
    std::printf(",\"request_go\":");
    print_opt_go(pairing.requester());
    std::printf(",\"offer_go\":");
    std::optional<BluetoothAddress> offered{};
    for (int i = 0; i < 2; i++)
        if (pairing.offered_to(kGos[i])) offered = kGos[i];
    print_opt_go(offered);
    std::printf(",\"now\":%d,\"last_heard\":", now_ticks);
    if (last_heard)
        std::printf("{\"Some\":\"%s\"}", heard_name(*last_heard));
    else
        std::printf("\"None\"");
    std::printf(",\"last_ok\":%s}", last_ok ? "true" : "false");
}

}

int main() {
    PeerPin pin{};
    std::optional<Pairing> pairing_opt{};
    pairing_opt.emplace(pin);
    int now_ticks = 0;
    std::optional<Heard> last_heard{};
    bool last_ok = false;

    return run(
        [&] {
            pin = PeerPin{};
            pairing_opt.emplace(pin);
            now_ticks = 0;
            last_heard.reset();
            last_ok = false;
        },
        [&](const std::string& action, const std::vector<std::string>& args) {
            Pairing& pairing = *pairing_opt;
            last_heard.reset();
            last_ok = true;
            if (action == "tick") {
                now_ticks++;
                pairing.tick(static_cast<uint32_t>(now_ticks) * kTickMs);
            } else if (action == "hear") {
                const int idx = go_index(args.empty() ? "" : args[0]);
                const bool go_paired = arg_bool(args, 1);
                const bool new_conn = arg_bool(args, 2);
                if (idx >= 0)
                    last_heard = pairing.hear(kGos[idx], go_paired, new_conn,
                                              static_cast<uint32_t>(now_ticks) * kTickMs);
            } else if (action == "ask") {
                const int idx = go_index(args.empty() ? "" : args[0]);
                if (idx >= 0)
                    last_ok = pairing.ask(kGos[idx], static_cast<uint32_t>(now_ticks) * kTickMs);
            } else if (action == "answer") {
                last_ok = pairing.answer(static_cast<uint32_t>(now_ticks) * kTickMs);
            } else if (action == "withdraw") {
                const int idx = go_index(args.empty() ? "" : args[0]);
                const std::optional<BluetoothAddress> expected =
                    idx >= 0 ? std::optional<BluetoothAddress>(kGos[idx]) : std::nullopt;
                const bool was = pairing.requester() == expected;
                if (idx >= 0) pairing.withdraw(kGos[idx]);
                last_ok = was;
            }
        },
        [&] { print_state(pin, *pairing_opt, now_ticks, last_heard, last_ok); });
}
