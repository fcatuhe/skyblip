#include "core/radio/signal_check.h"

#include "core/flight/extrapolate.h"
#include "core/flight/state.h"
#include "protocols/common/geometry.h"

namespace skyblip::radio {

namespace {

constexpr int64_t kOctantNumerator = 4142;
constexpr int64_t kOctantDenominator = 10000;
constexpr int32_t kTwentyLog10TwoMilliDb = 6021;
constexpr int32_t kLog10FracMilliDb[17] = {0,    527,  1023, 1493, 1938, 2362, 2766, 3152, 3522,
                                           3876, 4217, 4545, 4861, 5166, 5460, 5745, 6021};

int32_t path_loss_db(uint32_t distance_m) {
    const uint32_t clamped = distance_m < 1 ? 1 : distance_m;
    int bit = 0;
    uint32_t shifted = clamped;
    while (shifted > 1) {
        shifted >>= 1;
        bit++;
    }
    const uint64_t rem = clamped - (uint32_t{1} << bit);
    const uint32_t scaled = static_cast<uint32_t>((rem << 12) >> bit);
    const uint32_t index = scaled >> 8;
    const uint32_t frac = scaled & 0xFFu;
    const int32_t lo = kLog10FracMilliDb[index];
    const int32_t hi = kLog10FracMilliDb[index + 1];
    const int32_t frac_mdb = lo + ((hi - lo) * static_cast<int32_t>(frac) + 128) / 256;
    const int32_t total_mdb = bit * kTwentyLog10TwoMilliDb + frac_mdb;
    return wire::divide_rounded(total_mdb, 1000);
}

int source_rank(model::Source source) {
    switch (source) {
        case model::Source::AdslUplink: return 0;
        case model::Source::AdslDirect: return 1;
        case model::Source::Alptas: return 2;
        case model::Source::Adsb: return 3;
        case model::Source::Own: return 4;
    }
    return 4;
}

}

const char* compass_word(Compass direction) {
    switch (direction) {
        case Compass::N: return "N";
        case Compass::NE: return "NE";
        case Compass::E: return "E";
        case Compass::SE: return "SE";
        case Compass::S: return "S";
        case Compass::SW: return "SW";
        case Compass::W: return "W";
        case Compass::NW: return "NW";
    }
    return "--";
}

Compass compass_of(int32_t north_m, int32_t east_m) {
    const int64_t abs_n = north_m < 0 ? -static_cast<int64_t>(north_m) : north_m;
    const int64_t abs_e = east_m < 0 ? -static_cast<int64_t>(east_m) : east_m;
    if (abs_e * kOctantDenominator <= abs_n * kOctantNumerator)
        return north_m >= 0 ? Compass::N : Compass::S;
    if (abs_n * kOctantDenominator <= abs_e * kOctantNumerator)
        return east_m >= 0 ? Compass::E : Compass::W;
    if (north_m >= 0) return east_m >= 0 ? Compass::NE : Compass::NW;
    return east_m >= 0 ? Compass::SE : Compass::SW;
}

int8_t expected_rssi_dbm(uint32_t distance_m, int8_t reference_dbm) {
    const int32_t expected = static_cast<int32_t>(reference_dbm) - path_loss_db(distance_m);
    if (expected < -128) return -128;
    if (expected > 127) return 127;
    return static_cast<int8_t>(expected);
}

int8_t SignalEmitter::rssi_dbm() const {
    const int32_t rounded = wire::divide_rounded<int32_t>(rssi_sixteenths_dbm, 16);
    if (rounded < -128) return -128;
    if (rounded > 127) return 127;
    return static_cast<int8_t>(rounded);
}

bool SignalCheck::direct_868(model::Source source) {
    return source == model::Source::AdslDirect || source == model::Source::Alptas;
}

void SignalCheck::damp_rssi(SignalEmitter& emitter, int8_t rssi_dbm) {
    const int32_t sample = static_cast<int32_t>(rssi_dbm) * kSixteenths;
    if (emitter.samples == 0) {
        emitter.rssi_sixteenths_dbm = sample;
    } else {
        emitter.rssi_sixteenths_dbm +=
            (sample - emitter.rssi_sixteenths_dbm) / kSignalDampingSamples;
    }
    if (emitter.samples < UINT16_MAX) emitter.samples++;
}

int SignalCheck::count_of(model::Source source) const {
    int found = 0;
    for (const SignalEmitter& emitter : emitters_)
        if (emitter.used && emitter.source == source) found++;
    return found;
}

SignalEmitter* SignalCheck::find(model::Source source, uint8_t mapping_table, uint32_t address) {
    for (SignalEmitter& emitter : emitters_) {
        if (!emitter.used) continue;
        if (emitter.source != source) continue;
        if (source == model::Source::AdslUplink) return &emitter;
        if (emitter.address_mapping_table == mapping_table && emitter.address == address)
            return &emitter;
    }
    return nullptr;
}

SignalEmitter* SignalCheck::admit(model::Source source) {
    if (source == model::Source::Adsb && count_of(model::Source::Adsb) >= kMaxAdsbEmitters) {
        SignalEmitter* oldest_adsb = nullptr;
        for (SignalEmitter& emitter : emitters_) {
            if (!emitter.used || emitter.source != model::Source::Adsb) continue;
            if (oldest_adsb == nullptr || emitter.heard_s < oldest_adsb->heard_s)
                oldest_adsb = &emitter;
        }
        if (oldest_adsb != nullptr) {
            *oldest_adsb = SignalEmitter{};
            oldest_adsb->used = true;
            return oldest_adsb;
        }
    }

    for (SignalEmitter& emitter : emitters_) {
        if (!emitter.used) {
            emitter = SignalEmitter{};
            emitter.used = true;
            return &emitter;
        }
    }

    SignalEmitter* victim = nullptr;
    for (SignalEmitter& emitter : emitters_) {
        if (source == model::Source::Adsb && emitter.source != model::Source::Adsb) continue;
        if (victim == nullptr) {
            victim = &emitter;
            continue;
        }
        const bool prefer_adsb = source != model::Source::Adsb &&
                                 emitter.source == model::Source::Adsb &&
                                 victim->source != model::Source::Adsb;
        const bool same_tier =
            (emitter.source == model::Source::Adsb) == (victim->source == model::Source::Adsb);
        if (prefer_adsb || (same_tier && emitter.heard_s < victim->heard_s)) victim = &emitter;
    }
    if (victim == nullptr) return nullptr;
    *victim = SignalEmitter{};
    victim->used = true;
    return victim;
}

void SignalCheck::hear(const model::Ownship& own, const model::AircraftObservation& observation,
                       uint32_t now_s) {
    if (!observation.rssi_valid) return;
    if (observation.source == model::Source::Own || observation.source == model::Source::AdslUplink)
        return;

    SignalEmitter* emitter =
        find(observation.source, observation.address_mapping_table, observation.address);
    if (emitter == nullptr) emitter = admit(observation.source);
    if (emitter == nullptr) return;

    emitter->source = observation.source;
    emitter->address_mapping_table = observation.address_mapping_table;
    emitter->address = observation.address;
    emitter->address_valid = !observation.no_track;
    emitter->airborne = flight::airborne(observation.flight_state);
    emitter->heard_s = now_s;
    damp_rssi(*emitter, observation.rssi_dbm);

    int32_t north_m = 0;
    int32_t east_m = 0;
    int32_t up_m = 0;
    bool up_valid = false;
    if (own.fix_valid && observation.position_valid &&
        flight::relative_north_east_up(own, observation, north_m, east_m, up_m, up_valid)) {
        const uint32_t ground_m = wire::hypotenuse(north_m, east_m);
        emitter->distance_m =
            up_valid ? wire::hypotenuse(static_cast<int32_t>(ground_m), up_m) : ground_m;
        emitter->direction = compass_of(north_m, east_m);
        emitter->distance_valid = true;
        if (direct_868(observation.source) && emitter->distance_m >= kDistanceFloorM &&
            emitter->distance_m <= kDistanceCeilingM) {
            const int8_t expected = expected_rssi_dbm(emitter->distance_m, kMBandReferenceDbm);
            emitter->diff_db =
                static_cast<int16_t>(static_cast<int16_t>(emitter->rssi_dbm()) - expected);
            emitter->diff_valid = true;
        } else {
            emitter->diff_valid = false;
        }
    } else {
        emitter->distance_valid = false;
        emitter->diff_valid = false;
    }
}

void SignalCheck::hear_uplink(int8_t rssi_dbm, bool rssi_valid, uint32_t now_s) {
    if (!rssi_valid) return;
    SignalEmitter* emitter = find(model::Source::AdslUplink, 0, 0);
    if (emitter == nullptr) emitter = admit(model::Source::AdslUplink);
    if (emitter == nullptr) return;

    emitter->source = model::Source::AdslUplink;
    emitter->address_mapping_table = 0;
    emitter->address = 0;
    emitter->address_valid = false;
    emitter->distance_valid = false;
    emitter->diff_valid = false;
    emitter->airborne = false;
    emitter->heard_s = now_s;
    damp_rssi(*emitter, rssi_dbm);
}

void SignalCheck::age_out(uint32_t now_s) {
    for (SignalEmitter& emitter : emitters_) {
        if (!emitter.used) continue;
        if (now_s >= emitter.heard_s && now_s - emitter.heard_s > kEmitterMaxAgeS)
            emitter = SignalEmitter{};
    }
}

void SignalCheck::clear() { emitters_ = {}; }

int SignalCheck::count() const {
    int active = 0;
    for (const SignalEmitter& emitter : emitters_)
        if (emitter.used) active++;
    return active;
}

const SignalEmitter* SignalCheck::at(int index) const {
    return (index >= 0 && index < kMaxEmitters) ? &emitters_[index] : nullptr;
}

bool SignalCheck::outranks(const SignalEmitter& a, const SignalEmitter& b) {
    const int rank_a = source_rank(a.source);
    const int rank_b = source_rank(b.source);
    if (rank_a != rank_b) return rank_a < rank_b;
    if (a.heard_s != b.heard_s) return a.heard_s > b.heard_s;
    if (a.distance_valid != b.distance_valid) return a.distance_valid;
    if (a.distance_valid && a.distance_m != b.distance_m) return a.distance_m < b.distance_m;
    return a.address < b.address;
}

int SignalCheck::snapshot(SignalEmitter* out, int capacity) const {
    if (out == nullptr || capacity <= 0) return 0;
    int taken = 0;
    for (const SignalEmitter& emitter : emitters_) {
        if (!emitter.used) continue;
        int pos = taken;
        while (pos > 0 && outranks(emitter, out[pos - 1])) pos--;
        if (pos >= capacity) continue;
        for (int j = (taken < capacity ? taken : capacity - 1); j > pos; j--) out[j] = out[j - 1];
        out[pos] = emitter;
        if (taken < capacity) taken++;
    }
    return taken;
}

SignalSummary SignalCheck::summary(bool own_airborne) const {
    SignalSummary result{};
    for (const SignalEmitter& emitter : emitters_) {
        if (!emitter.used) continue;
        result.total_emitters++;
        if (!direct_868(emitter.source) || !emitter.diff_valid) continue;
        if (own_airborne && !emitter.airborne) continue;
        if (!result.best_diff_valid || emitter.diff_db > result.best_diff_db) {
            result.best_diff_db = emitter.diff_db;
            result.best_diff_valid = true;
        }
        result.qualifying_emitters++;
    }

    if (own_airborne && result.qualifying_emitters >= kVerdictEmitterFloor) {
        result.verdict =
            result.best_diff_db <= kWeakMarginFloorDb ? SignalVerdict::Weak : SignalVerdict::Ok;
    } else {
        result.verdict = SignalVerdict::Waiting;
    }
    return result;
}

}
