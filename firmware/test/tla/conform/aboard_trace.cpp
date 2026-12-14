#include <array>
#include <cstdint>
#include <iostream>
#include <string>

#include "core/traffic/aboard.h"

namespace {

using skyblip::traffic::Aboard;
using skyblip::traffic::AboardTuning;

constexpr AboardTuning kTuning{-32, 16, 2000, 0, 1000};
constexpr uint32_t kTickMs = 1000;
constexpr std::array<int8_t, 3> kLevels{-40, -24, -8};

void emit_state(const Aboard<int, 2>& aboard, bool ticked, const char* action, uint32_t key,
                int8_t dbm, bool has_params) {
    const auto* held = aboard.held();
    std::cout << '{';
    if (action != nullptr) {
        std::cout << "\"action\":\"" << action << "\",";
        if (has_params) {
            std::cout << "\"params\":[" << key << ',' << static_cast<int>(dbm) << "],";
        }
    }
    std::cout << "\"state\":{\"ticked\":" << (ticked ? "true" : "false");
    if (ticked || action == nullptr || held != nullptr) {
        std::cout << ",\"held\":" << (held != nullptr ? "true" : "false");
    }
    if (held != nullptr) {
        std::cout << ",\"leaderKey\":" << held->key;
    }
    std::cout << "}}\n";
}

void run_scripted() {
    Aboard<int, 2> aboard(kTuning);
    uint32_t now_ms = 0;
    emit_state(aboard, false, nullptr, 0, 0, false);

    auto hear = [&](uint32_t key, int8_t dbm) {
        aboard.hear(key, true, dbm, now_ms);
        emit_state(aboard, false, "Hear", key, dbm, true);
    };
    auto tick = [&] {
        now_ms += kTickMs;
        aboard.tick(now_ms);
        emit_state(aboard, true, "Tick", 0, 0, false);
    };

    hear(1, -8);
    hear(2, -40);
    tick();
    hear(1, -8);
    tick();
    hear(1, -8);
    tick();
    hear(2, -8);
    tick();
    hear(3, -8);
    hear(2, -8);
    tick();
    hear(3, -8);
    tick();
    hear(3, -8);
    tick();
    tick();
    tick();
}

void run_random(uint32_t seed, int steps) {
    Aboard<int, 2> aboard(kTuning);
    uint32_t now_ms = 0;
    uint32_t state = seed;
    emit_state(aboard, false, nullptr, 0, 0, false);

    auto next_u32 = [&] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };

    for (int i = 0; i < steps; ++i) {
        if ((next_u32() % 3u) == 0u) {
            now_ms += kTickMs;
            aboard.tick(now_ms);
            emit_state(aboard, true, "Tick", 0, 0, false);
        } else {
            const uint32_t key = (next_u32() % 3u) + 1u;
            const int8_t dbm = kLevels[next_u32() % kLevels.size()];
            aboard.hear(key, true, dbm, now_ms);
            emit_state(aboard, false, "Hear", key, dbm, true);
        }
    }
}

}

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "scripted";
    if (mode == "scripted") {
        run_scripted();
    } else if (mode == "random") {
        const uint32_t seed = argc > 2 ? static_cast<uint32_t>(std::stoul(argv[2])) : 1u;
        const int steps = argc > 3 ? std::stoi(argv[3]) : 250;
        run_random(seed, steps);
    } else {
        return 2;
    }
    return 0;
}
