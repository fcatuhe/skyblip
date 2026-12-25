#ifndef SKYBLIP_CORE_POWER_STATION_CHARGE_H
#define SKYBLIP_CORE_POWER_STATION_CHARGE_H

#include <cstdint>
#include <optional>

#include "core/events/sensor.h"
#include "core/power/battery.h"
#include "core/power/charging.h"
#include "core/power/cutoff.h"
#include "core/power/wake.h"

namespace skyblip::power {

constexpr uint16_t kStationChargeTargetMv = 4000;
constexpr uint16_t kStationChargeCurrentMa = 500;
constexpr int16_t kStationChargeColdFloorDeciCelsius = 50;
constexpr int16_t kStationChargeHotCeilingDeciCelsius = 450;
constexpr uint8_t kStationOtaBatteryFloorPercent = 50;
constexpr uint32_t kStationTempStaleCeilingMs = 30000;
constexpr uint16_t kHardwarePowerOffMv = 3000;

inline constexpr Ladder kStationLadder{3600, 3450};

static_assert(climbs_in_order(kStationLadder), "the station warns, in order, before it goes flat");
static_assert(kBootLockoutMv < kStationLadder.critical_mv,
              "a station that boots on its cell is not critical at once");
static_assert(kHardwarePowerOffMv < kFlatMv,
              "the firmware switches off first, and the charger's own cutoff is the backstop");
static_assert(plausible_mv(kStationChargeTargetMv), "a full station cell reads as a cell");
static_assert(kStationChargeColdFloorDeciCelsius >= kChargeColdFloorDeciCelsius &&
                  kStationChargeHotCeilingDeciCelsius <= kChargeHotCeilingDeciCelsius,
              "the box may only narrow the charging window the die is held to");

struct StationChargeDecision {
    bool allow_charge{false};
    ChargeCondition condition{ChargeCondition::Unknown};
};

class StationChargeGate {
   public:
    void apply(const events::BarometerSample& sample);
    StationChargeDecision decide(bool external_power, uint32_t now_ms);

    static bool may_ota(bool external_power, bool soc_valid, uint8_t soc_percent);
    static std::optional<uint32_t> hours_left(uint8_t soc_percent, uint16_t pack_mah,
                                              uint16_t draw_ma);

   private:
    struct BoxTemperature {
        int16_t temperature_dc;
        uint32_t at_ms;
    };

    std::optional<BoxTemperature> box_{};
};

}

#endif
