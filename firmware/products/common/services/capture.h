#ifndef SKYBLIP_PRODUCTS_COMMON_SERVICES_CAPTURE_H
#define SKYBLIP_PRODUCTS_COMMON_SERVICES_CAPTURE_H

#include "core/diagnostics/payload.h"
#include "core/diagnostics/profile.h"
#include "products/common/services/config_service.h"
#include "products/common/services/record_store.h"
#include "runtime/service.h"

namespace skyblip::common {

class CaptureSettings {
   public:
    virtual ~CaptureSettings() = default;

    virtual void describe(diagnostics::Config& record) const = 0;
};

void order_capture(diagnostics::Recorder& recorder, comms::CaptureProfile profile);
comms::CaptureProfile capture_profile_of(diagnostics::Profile profile);

class CaptureService : public runtime::Service {
   public:
    static constexpr uint32_t kPublishPeriodMs = 1000;

    static constexpr uint32_t kDrainCeilingRecords = 16;

    static constexpr uint32_t kTailSlotsReserved = 2;

    static constexpr uint32_t kRotationRecords = 3;

    CaptureService(runtime::Context& context, RecordStore& store, const RecordStore& flights,
                   const CaptureSettings& settings, const ConfigService& config)
        : runtime::Service(context),
          store_(store),
          flights_(flights),
          settings_(settings),
          config_(config) {}

    Status setup() override;
    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;
    void park(uint32_t now_ms);

    bool available() const { return store_.available(); }
    bool capturing() const { return open_; }
    uint32_t session_id() const { return session_id_; }
    uint32_t records_written() const { return store_.session_records(); }
    uint32_t records_dropped() const { return context_.diagnostics.dropped(); }
    uint32_t sectors_owned() const { return store_.sectors_owned(); }
    bus::CaptureStop stopped() const { return stopped_; }

    uint32_t keeps_s(diagnostics::Profile profile) const;
    void describe(comms::Diagnostics& out) const;

   private:
    void open(uint32_t now_ms);
    void record_boot(uint32_t now_ms);
    void record_config(uint32_t now_ms);
    diagnostics::Record boot_record(const diagnostics::Instant& at) const;
    diagnostics::Record config_record(const diagnostics::Instant& at) const;
    diagnostics::Record rotation_gap_record(const diagnostics::Instant& at) const;
    Append append_rotation_batch(uint32_t now_ms);
    bool close(uint32_t now_ms);
    bool announce_rotation_on_close(uint32_t now_ms);
    bool write_end(uint32_t now_ms);
    void drain(uint32_t now_ms);
    uint32_t next_run(uint32_t most);
    bool announce_rotation(uint32_t now_ms);
    void stop_on_refusal(uint32_t now_ms);
    bool write_gap(uint32_t now_ms);
    void publish(uint32_t now_ms);
    bool publish_due(uint32_t now_ms) const;
    void count_toward_rate(diagnostics::Type type, uint32_t now_ms);
    uint32_t records_per_hour() const;
    uint32_t measured_records_per_hour() const;
    uint32_t reclaimable_flight_sectors() const;
    uint32_t growth_slots() const;
    uint32_t growth_sectors() const;
    static uint32_t span_s(uint32_t slots, uint32_t records_per_hour);

    RecordStore& store_;
    const RecordStore& flights_;
    const CaptureSettings& settings_;
    const ConfigService& config_;
    uint32_t session_id_{0};
    uint32_t opened_ms_{0};
    uint32_t steady_records_{0};
    uint32_t steady_written_ms_{0};
    uint32_t published_ms_{0};
    uint32_t lost_records_{0};
    uint32_t recycled_records_{0};
    bool published_{false};
    bus::CaptureStop stopped_{bus::CaptureStop::None};
    bool open_{false};
    bool ended_{false};
    uint8_t close_rotation_step_{0};

    diagnostics::Record run_[kMaxRunSlots]{};
    uint8_t scratch_[kMaxRunSlots * kStoreRecordBytes]{};
};

}

#endif
