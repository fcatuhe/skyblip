#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_BEARINGLESS_PACER_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_BEARINGLESS_PACER_H

#include <array>
#include <cstdint>

#include "core/comms/link_sessions.h"
#include "core/traffic/bearingless.h"
#include "products/skyblip_bravo/transponders.h"

namespace skyblip::bravo {

class BearinglessPacer {
   public:
    static constexpr uint32_t kBearinglessUpdateFloorMs = 1000;
    static constexpr uint32_t kBearinglessRefreshPeriodMs = 10000;
    static constexpr int kRecipients = static_cast<int>(comms::LinkSessions::kMaxSessions);

    static_assert(kBearinglessRefreshPeriodMs <
                      traffic::BearinglessTable::kBearinglessForgetS * 1000,
                  "a reading is sent again before the Go forgets the one it holds");

    bool owed(int recipient, int slot, const Transponders::Transponder& transponder,
              uint32_t now_ms) const {
        const Sent& sent = sent_[static_cast<size_t>(recipient)][static_cast<size_t>(slot)];
        if (!sent.used || sent.address != transponder.address) return true;
        if (sent.altitude_ms == transponder.altitude_ms) return false;
        if (sent.pressure_altitude_ft != transponder.pressure_altitude_ft)
            return now_ms - sent.at_ms >= kBearinglessUpdateFloorMs;
        return now_ms - sent.altitude_ms >= kBearinglessRefreshPeriodMs;
    }

    void spend(int recipient, int slot, const Transponders::Transponder& transponder,
               uint32_t now_ms) {
        sent_[static_cast<size_t>(recipient)][static_cast<size_t>(slot)] =
            Sent{transponder.address, transponder.altitude_ms, transponder.pressure_altitude_ft,
                 now_ms, true};
    }

    void forget(int recipient) { sent_[static_cast<size_t>(recipient)] = {}; }

   private:
    struct Sent {
        uint32_t address{0};
        uint32_t altitude_ms{0};
        int32_t pressure_altitude_ft{0};
        uint32_t at_ms{0};
        bool used{false};
    };

    std::array<std::array<Sent, Transponders::kMaxTransponders>, kRecipients> sent_{};
};

}

#endif
