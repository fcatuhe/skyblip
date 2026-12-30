#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_SERVICES_ADSB_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_SERVICES_ADSB_H

#include <array>
#include <cstdint>

#include "core/bus/bus.h"
#include "core/model/aircraft.h"
#include "ports/adsb_receiver.h"
#include "products/common/services/adsb_capture.h"
#include "products/skyblip_bravo/gate_reference.h"
#include "products/skyblip_bravo/level_capture.h"
#include "products/skyblip_bravo/own_transponder.h"
#include "products/skyblip_bravo/transponders.h"
#include "protocols/adsb/assembly.h"
#include "protocols/adsb/message.h"
#include "runtime/service.h"

namespace skyblip::bravo {

class AdsbService : public runtime::Service {
   public:
    static constexpr uint32_t kRecordPeriodMs = 1000;
    static constexpr int kFramesPerPassCeiling = events::kAdsbLoadFrames;
    static constexpr std::array<uint8_t, 12> kImpossibleFormats = {1, 2,  3,  6,  7,  8,
                                                                   9, 10, 12, 13, 14, 15};

    AdsbService(runtime::Context& context, bus::AdsbQueue& frames, ports::AdsbReceiver& receiver,
                const uint32_t& configured_aircraft_address, const GateReference& gate)
        : runtime::Service(context),
          frames_(frames),
          receiver_(receiver),
          configured_aircraft_address_(configured_aircraft_address),
          gate_(gate),
          capture_(context),
          level_capture_(context, transponders_) {}
    AdsbService(runtime::Context&, bus::AdsbQueue&, ports::AdsbReceiver&, const uint32_t&&,
                const GateReference&) = delete;

    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

    uint32_t crc() const;
    uint32_t unsupported() const;
    uint32_t folded() const { return folded_; }
    uint32_t repaired() const { return repaired_; }
    uint32_t repairs_refused() const { return repairs_refused_; }
    uint32_t positions() const { return positions_; }
    std::array<uint32_t, adsb::kDownlinkFormats> formats() const;
    const adsb::Assembly& assembly() const { return assembly_; }
    const common::AdsbCapture& capture() const { return capture_; }
    const OwnTransponder& own_transponder() const { return own_transponder_; }
    const Transponders& transponders() const { return transponders_; }
    static uint32_t impossible_formats(const ports::AdsbReceiverStatistics& statistics);

   private:
    static adsb::Reference reference(const model::Ownship& own);
    void hear(const events::AdsbFrame& frame, const adsb::Reference& here,
              const model::Ownship& own, uint32_t now_ms);
    void fold(const events::AdsbFrame& frame, const adsb::Message& message,
              const adsb::Reference& here, uint32_t now_ms);
    void refuse(Status status);
    void accrue_listening();
    void hold_bearingless(const model::Ownship& own, uint32_t now_s, uint32_t now_ms);
    void record_second(const GateChoice& gate, uint32_t now_ms);
    uint32_t record_period_ms() const;
    bool on_ground() const {
        return context_.state.flight.confirmed_state == flight::FlightState::Ground;
    }

    bus::AdsbQueue& frames_;
    ports::AdsbReceiver& receiver_;
    const uint32_t& configured_aircraft_address_;
    const GateReference& gate_;
    common::AdsbCapture capture_;
    LevelCapture level_capture_;
    adsb::Assembly assembly_{};
    OwnTransponder own_transponder_{};
    Transponders transponders_{};
    model::AircraftObservation observation_{};
    uint32_t crc_{0};
    uint32_t unsupported_{0};
    uint32_t folded_{0};
    uint32_t positions_{0};
    uint32_t repaired_{0};
    uint32_t repairs_refused_{0};
    uint32_t recorded_ms_{0};
    uint32_t aircraft_address_{0};
    uint32_t fifo_peak_frames_{0};
    uint32_t queue_peak_frames_{0};
    uint64_t listened_us_{0};
    uint64_t accounted_us_{0};
    bool listening_{false};
    bool recorded_{false};
};

}

#endif
