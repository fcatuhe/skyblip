#ifndef SKYBLIP_PRODUCTS_COMMON_SERVICES_ADSB_CAPTURE_H
#define SKYBLIP_PRODUCTS_COMMON_SERVICES_ADSB_CAPTURE_H

#include <array>
#include <cstdint>

#include "core/model/aircraft.h"
#include "protocols/adsb/assembly.h"
#include "runtime/service.h"

namespace skyblip::common {

class AdsbCapture {
   public:
    static constexpr uint32_t kRecordPeriodMs = adsb::kHeightDifferenceMaxAgeMs;
    static constexpr int kAircraft = adsb::Assembly::kMaxAircraft;
    static constexpr uint32_t kBudgetWindowMs = 1000;
    static constexpr uint32_t kBudgetCeilingRecords =
        static_cast<uint32_t>(kAircraft) * kBudgetWindowMs / kRecordPeriodMs;

    explicit AdsbCapture(runtime::Context& context) : context_(context) {}

    bool record(const model::AircraftObservation& observation, uint32_t now_ms);

    uint32_t refused() const { return refused_; }

   private:
    struct Recorded {
        uint32_t address{0};
        uint32_t at_ms{0};
        uint8_t address_mapping_table{0};
    };

    runtime::Context& context_;
    std::array<Recorded, kAircraft> recorded_{};
    int held_{0};
    std::array<uint32_t, kBudgetCeilingRecords> spent_at_ms_{};
    uint32_t spent_{0};
    uint32_t oldest_spent_{0};
    uint32_t refused_{0};

    bool affordable(uint32_t now_ms) const;
    void spend(uint32_t now_ms);
    Recorded* find(uint8_t address_mapping_table, uint32_t address);
    Recorded* vacancy(uint32_t now_ms);
};

}

#endif
