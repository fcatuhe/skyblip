#ifndef SKYBLIP_PRODUCTS_COMMON_SERVICES_NMEA_H
#define SKYBLIP_PRODUCTS_COMMON_SERVICES_NMEA_H

#include "core/events/link.h"
#include "core/gnss/nmea.h"
#include "core/traffic/alarm.h"
#include "core/traffic/table.h"
#include "products/common/services/config_service.h"
#include "runtime/service.h"

namespace skyblip::common {

class NmeaService : public runtime::Service {
   public:
    static constexpr uint32_t kMovingTargetRedrawPeriodMs = 1000;

    static constexpr uint32_t kTargetRefreshCeilingMs = traffic::kAlertMaxAgeMs;
    static constexpr int kPassesPerRefreshCeiling =
        static_cast<int>(kTargetRefreshCeilingMs / kMovingTargetRedrawPeriodMs);

    static constexpr int kTargetsPerPass =
        (traffic::TrafficTable::kMaxTargets + kPassesPerRefreshCeiling - 1) /
        kPassesPerRefreshCeiling;
    static_assert(kTargetsPerPass * kPassesPerRefreshCeiling >= traffic::TrafficTable::kMaxTargets,
                  "a full table would not be refreshed inside its bound");

    static constexpr uint32_t kPassDeferralCeilingMs = 100;

    static constexpr uint32_t kWholeSecondWaitMs = gnss::kSolutionLatencyCeilingMs;

    static constexpr uint32_t kPassGapFloorMs = 500;

    static constexpr int kFrameBytes = 244;

    static constexpr int kSentenceBytes = 128;

    static constexpr int kStatusSentences = 6;
    static constexpr int kNonDirectionalPerPass = 1;
    static constexpr int kMaxPassSentences =
        kStatusSentences + kNonDirectionalPerPass + kTargetsPerPass;
    static constexpr int kPassBytes = kMaxPassSentences * kSentenceBytes;

    NmeaService(runtime::Context& context, const ConfigService& config)
        : runtime::Service(context), config_(config) {}

    Status setup() override;
    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

    uint32_t link_drops() const { return link_drops_; }
    bool enabled() const { return enabled_; }

   private:
    bool listening() const;
    void note_whole_second(uint32_t now_ms);
    bool pass_due(uint32_t now_ms);
    uint32_t wait_for_pass_ms(uint32_t now_ms) const;
    void run_pass(uint32_t now_ms);
    void emit_status(uint32_t now_ms);
    void emit_ownship(uint32_t now_ms);
    const model::Ownship* unsent_solution() const;
    void emit_altitude();
    void emit_vario_and_battery();
    void emit_targets(uint32_t now_ms);
    void emit_non_directional(const model::Ownship& own);
    void write(const char* sentence, int bytes);
    void drain();
    void abandon_pass();

    struct Resume {
        int end;
        int cursor;
    };

    const ConfigService& config_;
    char pass_[kPassBytes]{};
    char sentence_[kSentenceBytes]{};
    Resume resumes_[kTargetsPerPass]{};
    int resume_count_{0};
    int pass_bytes_{0};
    int pass_sent_{0};
    uint32_t last_pass_ms_{0};
    uint32_t landed_second_s_{0};
    uint32_t landed_at_ms_{0};
    uint32_t passed_second_s_{0};
    uint32_t held_since_ms_{0};
    uint32_t sent_second_s_{0};
    uint32_t sent_utc_s_{0};
    uint32_t link_drops_{0};
    int payload_{ports::kMinimumLinkPayloadBytes};
    uint16_t sent_utc_ms_{0};
    int cursor_{0};
    bool passed_once_{false};
    bool sent_solution_{false};
    bool sent_fix_valid_{false};
    bool held_{false};
    bool enabled_{false};
};

}

#endif
