#include "core/annunciation/annunciator.h"

namespace skyblip::annunciation {

Tune tune_for(Voice voice, traffic::Level level) {
    switch (voice) {
        case Voice::None: return Tune{};
        case Voice::FirstFix: return kFirstFixTune;
        case Voice::PeerLost: return kPeerLostTune;
        case Voice::Traffic:
            switch (level) {
                case traffic::Level::None: return Tune{};
                case traffic::Level::Advisory: return kAdvisoryTune;
            }
    }
    return Tune{};
}

Command Policy::update(const Situation& situation, uint32_t now_ms) {
    if (!situation.running || !situation.enabled) {
        release(now_ms);
        return emit();
    }

    if (situation.level != traffic::Level::None) {
        if (voice_ != Voice::Traffic || level_ != situation.level || situation.announced)
            begin(Voice::Traffic, situation.level, now_ms);
    } else if (voice_ == Voice::Traffic) {
        release(now_ms);
    }

    if (situation.peer_lost && voice_ != Voice::Traffic)
        begin(Voice::PeerLost, traffic::Level::None, now_ms);
    if (situation.first_fix && voice_ != Voice::Traffic && voice_ != Voice::PeerLost)
        begin(Voice::FirstFix, traffic::Level::None, now_ms);

    advance(now_ms);
    return emit();
}

void Policy::begin(Voice voice, traffic::Level level, uint32_t now_ms) {
    const bool cutting_in = phase_on_;
    voice_ = voice;
    level_ = level;
    tune_ = tune_for(voice, level);
    if (tune_.count == 0) {
        release(now_ms);
        return;
    }
    note_index_ = 0;
    pitch_hz_ = tune_.notes[0].pitch_hz;
    if (cutting_in) {
        phase_ms_ = now_ms;
        silenced_at_ms_ = now_ms;
        silenced_ = true;
        phase_on_ = false;
        resting_before_tune_ = true;
    } else if (!resting_before_tune_) {
        if (silenced_ && now_ms - silenced_at_ms_ < kReannounceRestMs) {
            phase_ms_ = silenced_at_ms_;
            phase_on_ = false;
            resting_before_tune_ = true;
        } else {
            phase_ms_ = now_ms;
            phase_on_ = true;
        }
    }
}

void Policy::advance(uint32_t now_ms) {
    if (voice_ == Voice::None) return;
    while (true) {
        if (resting_before_tune_) {
            if (now_ms - phase_ms_ < kReannounceRestMs) return;
            phase_ms_ += kReannounceRestMs;
            resting_before_tune_ = false;
            phase_on_ = true;
            continue;
        }
        const Note& note = tune_.notes[note_index_];
        if (phase_on_) {
            if (now_ms - phase_ms_ < note.tone_ms) return;
            phase_ms_ += note.tone_ms;
            phase_on_ = false;
            silenced_at_ms_ = phase_ms_;
            silenced_ = true;
            continue;
        }
        if (note_index_ + 1 >= tune_.count) {
            if (voice_ != Voice::Traffic) release(now_ms);
            return;
        }
        if (now_ms - phase_ms_ < note.gap_ms) return;
        phase_ms_ += note.gap_ms;
        note_index_++;
        pitch_hz_ = tune_.notes[note_index_].pitch_hz;
        phase_on_ = true;
    }
}

void Policy::release(uint32_t now_ms) {
    if (phase_on_) {
        silenced_at_ms_ = now_ms;
        silenced_ = true;
    } else if (resting_before_tune_) {
        silenced_at_ms_ = phase_ms_;
        silenced_ = true;
    }
    voice_ = Voice::None;
    pitch_hz_ = 0;
    level_ = traffic::Level::None;
    phase_on_ = false;
    resting_before_tune_ = false;
}

Command Policy::emit() {
    Command command{};
    command.tone_on = voice_ != Voice::None && phase_on_;
    command.tone_hz = command.tone_on ? pitch_hz_ : 0;
    command.tone_changed =
        command.tone_on != commanded_sounding_ || command.tone_hz != commanded_pitch_hz_;
    command.vibrating = command.tone_on && felt(voice_);
    command.vibration_changed = command.vibrating != commanded_vibrating_;
    commanded_sounding_ = command.tone_on;
    commanded_pitch_hz_ = command.tone_hz;
    commanded_vibrating_ = command.vibrating;
    return command;
}

}
