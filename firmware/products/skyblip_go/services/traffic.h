#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_SERVICES_TRAFFIC_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_SERVICES_TRAFFIC_H

#include <cstdint>

#include "core/events/rf.h"
#include "core/model/aircraft.h"
#include "core/protocol/adsl.h"
#include "core/protocol/adsl_uplink.h"
#include "core/protocol/air.h"
#include "core/protocol/alptas.h"
#include "core/radio/log.h"
#include "core/traffic/callsigns.h"
#include "core/traffic/versions.h"
#include "products/common/traffic_settings.h"
#include "products/skyblip_go/own_flarm.h"
#include "runtime/service.h"

namespace skyblip::go {

class TrafficService : public runtime::Service {
   public:
    TrafficService(runtime::Context& context, bus::RfQueue& rf, common::TrafficSettings settings,
                   const uint32_t& flarm_id, traffic::VersionTable& versions)
        : runtime::Service(context),
          rf_(rf),
          settings_(settings),
          flarm_id_(flarm_id),
          versions_(versions) {}

    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

   private:
    void on_frame(const events::RfEvent& event, uint32_t now_ms);
    void on_uplink(const events::RfEvent& event, const events::Stamp& stamp, uint32_t now_ms);
    void count_refusal(radio::Verdict outcome);
    events::Stamp stamp_for(const events::RfEvent& event, uint32_t now_ms) const;
    static uint32_t keyed_utc_s(const events::Stamp& stamp, uint32_t now_s);
    void log(const events::RfEvent& event, const events::Stamp& stamp, radio::Verdict outcome,
             const model::AircraftObservation* observation = nullptr, int8_t key_offset_s = 0);
    radio::Verdict decode_adsl(protocol::Frame& frame, uint32_t utc_s, const events::Stamp& stamp,
                               model::AircraftObservation& observation, bool& relayed);
    radio::Verdict learn_status(const adsl::Packet& packet, uint32_t utc_s,
                                model::AircraftObservation& observation);
    radio::Verdict learn_callsign(const adsl::Packet& packet, uint32_t utc_s,
                                  model::AircraftObservation& observation);
    radio::Verdict decode_alptas(protocol::Frame& frame, uint32_t utc_s, const events::Stamp& stamp,
                                 model::AircraftObservation& observation, int8_t& key_offset_s);
    static bool names_its_sender(radio::Verdict outcome);
    bool on_ground() const {
        return context_.state.flight.confirmed_state == flight::FlightState::Ground;
    }
    static radio::Verdict verdict_of(Status decoded);

    protocol::AdslUplink uplink_codec_{};
    protocol::AlptasReceiver alptas_receiver_{};
    bus::RfQueue& rf_;
    common::TrafficSettings settings_;
    const uint32_t& flarm_id_;
    traffic::VersionTable& versions_;
    OwnFlarm own_flarm_{};
};

}

#endif
