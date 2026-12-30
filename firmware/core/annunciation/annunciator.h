#ifndef SKYBLIP_CORE_ANNUNCIATION_ANNUNCIATOR_H
#define SKYBLIP_CORE_ANNUNCIATION_ANNUNCIATOR_H

#include <algorithm>
#include <cstdint>

#include "core/traffic/alarm.h"

namespace skyblip::annunciation {

constexpr uint16_t kShortestBlipEarCanPlaceMs = 90;

constexpr uint16_t kTuneSixteenthMs = kShortestBlipEarCanPlaceMs;

struct Note {
    uint16_t pitch_hz;
    uint16_t tone_ms;
    uint16_t gap_ms;
};

struct Tune {
    const Note* notes;
    uint8_t count;
};

template <uint8_t N>
constexpr Tune tune_of(const Note (&notes)[N]) {
    return Tune{notes, N};
}

constexpr uint16_t kNoteA7Hz = 3520;
constexpr uint16_t kNoteCSharp8Hz = 4435;

constexpr uint16_t kAdvisorySkyMs = 2 * kTuneSixteenthMs;
constexpr uint16_t kAdvisoryBlipMs = kTuneSixteenthMs;
constexpr uint16_t kAdvisoryRestMs = 3 * kTuneSixteenthMs;
constexpr uint16_t kAdvisoryLongBlipMs = 3 * kTuneSixteenthMs;

inline constexpr Note kAdvisoryCall[] = {
    {kNoteA7Hz, kAdvisorySkyMs, 0},
    {kNoteCSharp8Hz, kAdvisoryBlipMs, kAdvisoryRestMs},
    {kNoteA7Hz, kAdvisorySkyMs, 0},
    {kNoteCSharp8Hz, kAdvisoryLongBlipMs, 0},
};
inline constexpr Tune kAdvisoryTune = tune_of(kAdvisoryCall);

constexpr uint16_t kNoteC7Hz = 2093;
constexpr uint16_t kNoteE7Hz = 2637;
constexpr uint16_t kNoteG7Hz = 3136;

constexpr uint16_t kFirstFixTempoBpm = 200;
constexpr uint16_t kFirstFixEighthMs = 60000 / kFirstFixTempoBpm / 2;
constexpr uint16_t kFirstFixNoteMs = (7 * kFirstFixEighthMs + 9 / 2) / 9;
constexpr uint16_t kFirstFixNextBeatMs = kFirstFixEighthMs - kFirstFixNoteMs;
constexpr uint16_t kFirstFixSkipBeatMs = 2 * kFirstFixEighthMs - kFirstFixNoteMs;
constexpr uint16_t kFirstFixLastNoteMs = 2 * kFirstFixEighthMs;

inline constexpr Note kFirstFixJingle[] = {
    {kNoteE7Hz, kFirstFixNoteMs, kFirstFixNextBeatMs},
    {kNoteE7Hz, kFirstFixNoteMs, kFirstFixSkipBeatMs},
    {kNoteE7Hz, kFirstFixNoteMs, kFirstFixSkipBeatMs},
    {kNoteC7Hz, kFirstFixNoteMs, kFirstFixNextBeatMs},
    {kNoteE7Hz, kFirstFixNoteMs, kFirstFixSkipBeatMs},
    {kNoteG7Hz, kFirstFixLastNoteMs, 0},
};
inline constexpr Tune kFirstFixTune = tune_of(kFirstFixJingle);

constexpr uint16_t kPeerLostNoteMs = 3 * kTuneSixteenthMs;

inline constexpr Note kPeerLostTone[] = {{kNoteC7Hz, kPeerLostNoteMs, 0}};
inline constexpr Tune kPeerLostTune = tune_of(kPeerLostTone);

constexpr uint16_t shortest_phase_ms(Tune tune) {
    uint16_t shortest = 0xFFFF;
    for (uint8_t i = 0; i < tune.count; i++) {
        shortest = std::min(tune.notes[i].tone_ms, shortest);
        if (tune.notes[i].gap_ms != 0) shortest = std::min(tune.notes[i].gap_ms, shortest);
    }
    return shortest;
}

constexpr uint16_t kReannounceRestMs = kTuneSixteenthMs;

constexpr uint16_t kShortestAlarmPhaseMs = std::min(
    {shortest_phase_ms(kAdvisoryTune), shortest_phase_ms(kPeerLostTune), kReannounceRestMs});
static_assert(kShortestAlarmPhaseMs >= kShortestBlipEarCanPlaceMs, "a phase the ear cannot place");

constexpr uint16_t longest_call_ms(Tune tune) {
    uint16_t longest = 0;
    uint16_t call = 0;
    for (uint8_t i = 0; i < tune.count; i++) {
        call = static_cast<uint16_t>(call + tune.notes[i].tone_ms);
        longest = std::max(call, longest);
        if (tune.notes[i].gap_ms != 0) call = 0;
    }
    return longest;
}

constexpr uint8_t calls(Tune tune) {
    uint8_t count = tune.count > 0 ? 1 : 0;
    for (uint8_t i = 0; i + 1 < tune.count; i++)
        if (tune.notes[i].gap_ms != 0) count++;
    return count;
}

constexpr uint16_t kAnnunciatorOnCeilingMs = 2000;
static_assert(longest_call_ms(kAdvisoryTune) < kAnnunciatorOnCeilingMs &&
                  longest_call_ms(kFirstFixTune) < kAnnunciatorOnCeilingMs &&
                  longest_call_ms(kPeerLostTune) < kAnnunciatorOnCeilingMs,
              "the guard would cut a call the policy means to play");

enum class Voice : uint8_t { None, FirstFix, PeerLost, Traffic };

constexpr bool felt(Voice voice) { return voice == Voice::Traffic; }

Tune tune_for(Voice voice, traffic::Level level);

struct Situation {
    traffic::Level level{traffic::Level::None};
    bool announced{false};
    bool first_fix{false};
    bool peer_lost{false};
    bool enabled{true};
    bool running{true};
};

struct Command {
    bool tone_on{false};
    uint16_t tone_hz{0};
    bool tone_changed{false};
    bool vibrating{false};
    bool vibration_changed{false};
};

class Policy {
   public:
    Command update(const Situation& situation, uint32_t now_ms);

    Voice voice() const { return voice_; }
    traffic::Level announcing_level() const {
        return voice_ == Voice::Traffic ? level_ : traffic::Level::None;
    }
    bool calling() const {
        return voice_ == Voice::Traffic &&
               (phase_on_ || resting_before_tune_ || note_index_ + 1 < tune_.count);
    }
    bool sounding() const { return commanded_sounding_; }
    bool vibrating() const { return commanded_vibrating_; }

   private:
    void begin(Voice voice, traffic::Level level, uint32_t now_ms);
    void advance(uint32_t now_ms);
    void release(uint32_t now_ms);
    Command emit();

    Tune tune_{};
    Voice voice_{Voice::None};
    uint16_t pitch_hz_{0};
    uint16_t commanded_pitch_hz_{0};
    traffic::Level level_{traffic::Level::None};
    uint8_t note_index_{0};
    uint32_t phase_ms_{0};
    uint32_t silenced_at_ms_{0};
    bool phase_on_{false};
    bool resting_before_tune_{false};
    bool silenced_{false};
    bool commanded_sounding_{false};
    bool commanded_vibrating_{false};
};

}

#endif
