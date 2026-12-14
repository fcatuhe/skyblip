#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_TRANSPONDERS_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_TRANSPONDERS_H

#include <array>
#include <cstdint>

#include "core/traffic/table.h"
#include "protocols/adsb/assembly.h"
#include "protocols/adsb/message.h"

namespace skyblip::bravo {

class Transponders {
   public:
    static constexpr int kMaxTransponders = adsb::Assembly::kMaxAircraft;
    // TODO: fc 18nov26 30 s misses a dozen squitters 2.4 s apart, unverified until #239 benches it
    static constexpr uint32_t kTransponderForgetMs = 30000;
    static constexpr uint32_t kAltitudeMaxAgeMs = kTransponderForgetMs;
    static constexpr uint32_t kBearinglessSettleMs = 5000;

    struct Transponder {
        uint32_t address{0};
        uint32_t admitted_ms{0};
        uint32_t heard_ms{0};
        uint32_t altitude_ms{0};
        uint8_t emitter{0};
        int32_t pressure_altitude_ft{0};
        bool extended_squitter{false};
        bool altitude_heard{false};
        bool used{false};
    };

    bool hear(const adsb::Message& message, uint32_t now_ms);
    void age_out(uint32_t now_ms);

    int count() const;
    int mode_s_only() const;
    int mode_s_only_with_altitude(uint32_t now_ms) const;
    uint32_t unmatched() const { return unmatched_; }
    uint8_t emitter(uint32_t address) const;
    const Transponder* at(int slot) const {
        return (slot >= 0 && slot < kMaxTransponders) ? &transponders_[static_cast<size_t>(slot)]
                                                      : nullptr;
    }
    static bool altitude_fresh(const Transponder& transponder, uint32_t now_ms) {
        return transponder.used && transponder.altitude_heard &&
               now_ms - transponder.altitude_ms <= kAltitudeMaxAgeMs;
    }
    static bool bearingless(const Transponder& transponder, uint32_t aircraft_address,
                            const traffic::TrafficTable& placed, uint32_t now_ms);
    static uint32_t altitude_at_s(const Transponder& transponder, uint32_t now_s, uint32_t now_ms) {
        return now_s - (now_ms - transponder.altitude_ms) / 1000;
    }

   private:
    static void read_altitude(Transponder& transponder, int32_t pressure_altitude_ft,
                              uint32_t now_ms);
    Transponder* find(uint32_t address);
    const Transponder* find(uint32_t address) const;
    Transponder* admit(uint32_t address, uint32_t now_ms);

    std::array<Transponder, kMaxTransponders> transponders_{};
    uint32_t unmatched_{0};
};

}

#endif
