#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_LEVEL_CAPTURE_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_LEVEL_CAPTURE_H

#include <cstdint>

#include "core/diagnostics/payload.h"
#include "core/events/adsb.h"
#include "core/model/ownship.h"
#include "protocols/adsb/message.h"
#include "runtime/service.h"

namespace skyblip::bravo {

class LevelCapture {
   public:
    static constexpr uint32_t kPositionMaxAgeMs = 3000;

    explicit LevelCapture(runtime::Context& context) : context_(context) {}

    bool record(const events::AdsbFrame& frame, const adsb::Message& message,
                const model::Ownship& own, uint32_t aircraft_address, uint32_t now_ms);

   private:
    void place(const adsb::Message& message, const model::Ownship& own, uint32_t heard_ms,
               diagnostics::Level& out) const;
    static void lift_from_reply(const adsb::Message& message, const model::Ownship& own,
                                diagnostics::Level& out);

    runtime::Context& context_;
};

}

#endif
