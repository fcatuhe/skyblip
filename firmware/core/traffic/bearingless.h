#ifndef SKYBLIP_CORE_TRAFFIC_BEARINGLESS_H
#define SKYBLIP_CORE_TRAFFIC_BEARINGLESS_H

#include <array>
#include <cstdint>

#include "core/model/ownship.h"
#include "core/traffic/callsigns.h"
#include "core/traffic/limits.h"
#include "core/traffic/table.h"

namespace skyblip::traffic {

struct Bearingless {
    uint32_t address{0};
    int32_t pressure_altitude_ft{0};
    uint32_t at_s{0};
    bool used{false};
};

struct BearinglessRow {
    uint32_t address{0};
    int32_t up_m{0};
    const char* callsign{nullptr};
};

class BearinglessTable {
   public:
    static constexpr int kMaxBearingless = 16;
    static constexpr uint32_t kBearinglessForgetS = 30;

    void set_aircraft_address(uint32_t address);
    void set_own_reference(const model::Ownship& own) { own_ = own; }
    void update(uint32_t address, int32_t pressure_altitude_ft, uint32_t at_s, uint32_t now_s);
    void age_out(uint32_t now_s);

    int count() const;
    const Bearingless* at(int i) const {
        return (i >= 0 && i < kMaxBearingless) ? &slots_[static_cast<size_t>(i)] : nullptr;
    }

   private:
    Bearingless* find(uint32_t address);
    Bearingless* room_for(const Bearingless& heard, uint32_t now_s);
    bool yields(const Bearingless& heard, const Bearingless& other) const;

    std::array<Bearingless, kMaxBearingless> slots_{};
    model::Ownship own_{};
    uint32_t aircraft_address_{0};
};

struct BearinglessRanking {
    int shown{0};
    int more{0};
};

BearinglessRanking rank_bearingless(const BearinglessTable& table, const TrafficTable& placed,
                                    const CallsignTable& callsigns, const model::Ownship& own,
                                    BearinglessRow* out, int capacity);

}

#endif
