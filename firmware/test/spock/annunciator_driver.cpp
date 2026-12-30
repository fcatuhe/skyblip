#include <cstdio>
#include <string>
#include <vector>

#include "core/annunciation/annunciator.h"
#include "driver.h"

using namespace skyblip;
using namespace skyblip::annunciation;
using namespace skyblip::spock_driver;
using skyblip::traffic::Level;

namespace {

constexpr uint32_t kStepMs = 30;

const char* voice_name(Voice voice) {
    switch (voice) {
        case Voice::None: return "None";
        case Voice::FirstFix: return "FirstFix";
        case Voice::PeerLost: return "PeerLost";
        case Voice::Traffic: return "Traffic";
    }
    return "None";
}

struct Obs {
    Voice voice{Voice::None};
    bool sounding{false};
    bool vibrating{false};
    int on_ms{0};
    int off_ms{90};
    bool had_sound{false};
    int last_gap_before_alarm_ms{90};
    bool enabled{true};
    bool running{true};
    bool level_advisory{false};
};

void print_state(const Obs& obs) {
    std::printf(
        "{\"voice\":\"%s\",\"sounding\":%s,\"vibrating\":%s,"
        "\"on_ms\":%d,\"off_ms\":%d,\"had_sound\":%s,\"last_gap_before_alarm_ms\":%d,"
        "\"enabled\":%s,\"running\":%s,\"level_advisory\":%s}",
        voice_name(obs.voice), obs.sounding ? "true" : "false", obs.vibrating ? "true" : "false",
        obs.on_ms, obs.off_ms, obs.had_sound ? "true" : "false", obs.last_gap_before_alarm_ms,
        obs.enabled ? "true" : "false", obs.running ? "true" : "false",
        obs.level_advisory ? "true" : "false");
}

}

int main() {
    Policy policy{};
    Obs obs{};
    uint32_t now_ms = 1000;
    return run(
        [&] {
            policy = Policy{};
            obs = Obs{};
            now_ms = 1000;
        },
        [&](const std::string&, const std::vector<std::string>& args) {
            Situation situation{};
            situation.level = arg_bool(args, 0) ? Level::Advisory : Level::None;
            situation.announced = arg_bool(args, 1);
            situation.first_fix = arg_bool(args, 2);
            situation.peer_lost = arg_bool(args, 3);
            situation.enabled = arg_bool(args, 4);
            situation.running = arg_bool(args, 5);

            const Command command = policy.update(situation, now_ms);
            now_ms += kStepMs;

            const bool prev_sounding = obs.sounding;
            const bool next_sounding = command.tone_on;
            const Voice next_voice = policy.voice();
            const bool started_sound = !prev_sounding && next_sounding;
            if (started_sound && obs.had_sound &&
                (next_voice == Voice::Traffic || next_voice == Voice::PeerLost)) {
                obs.last_gap_before_alarm_ms = obs.off_ms;
            }
            if (next_sounding) {
                obs.on_ms = prev_sounding ? obs.on_ms + static_cast<int>(kStepMs)
                                          : static_cast<int>(kStepMs);
                obs.off_ms = 0;
            } else {
                obs.off_ms = prev_sounding ? static_cast<int>(kStepMs)
                                           : std::min(obs.off_ms + static_cast<int>(kStepMs), 90);
                obs.on_ms = 0;
            }
            obs.voice = next_voice;
            obs.sounding = next_sounding;
            obs.vibrating = command.vibrating;
            obs.had_sound = obs.had_sound || next_sounding;
            obs.enabled = situation.enabled;
            obs.running = situation.running;
            obs.level_advisory = situation.level == Level::Advisory;
        },
        [&] { print_state(obs); });
}
