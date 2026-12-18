#ifndef SKYBLIP_PRODUCTS_COMMON_SERVICES_FLIGHT_LOG_H
#define SKYBLIP_PRODUCTS_COMMON_SERVICES_FLIGHT_LOG_H

#include "core/comms/log_link.h"
#include "core/diagnostics/payload.h"
#include "core/flight/log_events.h"
#include "core/flight/log_session.h"
#include "core/traffic/table.h"
#include "products/common/services/config_service.h"
#include "products/common/services/record_store.h"
#include "runtime/service.h"

namespace skyblip::common {

static_assert(flight::kLogTargetSlots == traffic::TrafficTable::kMaxTargets,
              "the flight log follows one target per traffic table slot");

class FlightLogService : public runtime::Service {
   public:
    FlightLogService(runtime::Context& context, RecordStore& flights, RecordStore* diagnostics,
                     ConfigService& config)
        : runtime::Service(context),
          flights_(flights),
          diagnostics_(diagnostics),
          config_(config) {}

    Status setup() override;
    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

    void erase(const events::Peer& asked_by) {
        erase_peer_ = asked_by;
        erase_ack_pending_ = false;
        flights_.begin_erase();
    }

    bool available() const { return flights_.available(); }
    bool recording() const { return session_.recording(); }
    uint32_t session_id() const { return session_.session_id(); }
    uint32_t records_written() const { return flights_.records_written(); }
    uint32_t records_dropped() const { return session_.dropped(); }
    uint32_t events_dropped() const { return events_.dropped(); }
    uint32_t sessions_on_flash() const { return flights_.sessions(); }
    uint32_t sectors_owned() const { return flights_.sectors_owned(); }
    bool erasing() const { return flights_.erasing(); }
    const flight::LogRing& ring() const { return flights_.ring(); }
    uint32_t recovery_bytes_read() const { return flights_.pool().scan_bytes_read(); }
    uint32_t link_drops() const { return flights_.pool().link_drops(); }

   private:
    void watch(uint32_t now_ms);
    flight::LogStatus status_now() const;
    void drain(uint32_t now_ms);
    bool drain_events(uint32_t now_ms);
    void serve_link(uint32_t now_ms);
    void deliver_erase_ack();
    void abandon_reads();
    bool replying() const;
    void handle(const comms::LogRequest& request);
    void record_link(diagnostics::LinkAction action, uint16_t session, uint16_t frame_bytes,
                     uint32_t now_ms);
    void watch_link_drops(uint32_t now_ms);
    RecordStore* store_for(comms::LogStore store);
    void answer(const events::Peer& peer, comms::LogStore store, bool ok, link::Reason reason);
    bool in_flight() const;

    RecordStore& flights_;
    RecordStore* const diagnostics_;
    ConfigService& config_;
    flight::LogSession session_{};
    flight::LogEvents events_{};
    uint32_t recorded_drops_{0};
    uint16_t last_asker_session_{0};
    events::Peer erase_peer_{0, 0};
    bool erase_ack_pending_{false};

    uint8_t scratch_[kStoreRecordBytes]{};
};

}

#endif
