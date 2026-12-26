#ifndef SKYBLIP_CORE_RADIO_SIGNAL_CHECK_H
#define SKYBLIP_CORE_RADIO_SIGNAL_CHECK_H

#include <array>
#include <cstdint>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"

namespace skyblip::radio {

enum class Compass : uint8_t { N = 0, NE = 1, E = 2, SE = 3, S = 4, SW = 5, W = 6, NW = 7 };

const char* compass_word(Compass direction);
Compass compass_of(int32_t north_m, int32_t east_m);
int8_t expected_rssi_dbm(uint32_t distance_m, int8_t reference_dbm);

enum class SignalVerdict : uint8_t { Waiting = 0, Ok = 1, Weak = 2 };

struct SignalEmitter {
    model::Source source{model::Source::AdslDirect};
    uint8_t address_mapping_table{0};
    uint32_t address{0};
    uint32_t distance_m{0};
    Compass direction{Compass::N};
    int32_t rssi_sixteenths_dbm{0};
    int16_t diff_db{0};
    uint32_t heard_s{0};
    uint16_t samples{0};
    bool address_valid{false};
    bool distance_valid{false};
    bool diff_valid{false};
    bool airborne{false};
    bool used{false};

    int8_t rssi_dbm() const;
};

struct SignalSummary {
    SignalVerdict verdict{SignalVerdict::Waiting};
    int16_t best_diff_db{0};
    bool best_diff_valid{false};
    int qualifying_emitters{0};
    int total_emitters{0};
};

class SignalCheck {
   public:
    static constexpr int kMaxEmitters = 16;
    static constexpr int kMaxAdsbEmitters = 4;
    static constexpr uint32_t kEmitterMaxAgeS = 180;
    static constexpr uint32_t kDistanceFloorM = 20;
    static constexpr uint32_t kDistanceCeilingM = 30000;
    static constexpr int32_t kSignalDampingSamples = 4;
    static constexpr int kVerdictEmitterFloor = 3;
    static constexpr int16_t kWeakMarginFloorDb = -22;
    static constexpr int8_t kMBandReferenceDbm = -15;
    static constexpr int8_t kOBandReferenceDbm = -2;

    void hear(const model::Ownship& own, const model::AircraftObservation& observation,
              uint32_t now_s);
    void hear_uplink(int8_t rssi_dbm, bool rssi_valid, uint32_t now_s);
    void age_out(uint32_t now_s);
    void clear();

    int count() const;
    const SignalEmitter* at(int index) const;
    int snapshot(SignalEmitter* out, int capacity) const;
    SignalSummary summary(bool own_airborne) const;

   private:
    static constexpr int32_t kSixteenths = 16;

    SignalEmitter* find(model::Source source, uint8_t mapping_table, uint32_t address);
    SignalEmitter* admit(model::Source source);
    int count_of(model::Source source) const;
    static bool direct_868(model::Source source);
    static void damp_rssi(SignalEmitter& emitter, int8_t rssi_dbm);
    static bool outranks(const SignalEmitter& a, const SignalEmitter& b);

    std::array<SignalEmitter, kMaxEmitters> emitters_{};
};

}

#endif
