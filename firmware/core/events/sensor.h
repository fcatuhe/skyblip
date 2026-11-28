#ifndef SKYBLIP_CORE_EVENTS_SENSOR_H
#define SKYBLIP_CORE_EVENTS_SENSOR_H

#include <cstdint>

namespace skyblip::events {
struct BarometerSample {
    uint32_t pressure_mpa;
    uint32_t at_ms;
    int16_t temperature_dc;
    bool temperature_valid;
};

struct AccelerometerSample {
    int16_t right_mg;
    int16_t up_mg;
    int16_t aft_mg;
    uint32_t at_ms;
};

// INFO: fc 28nov26 Unread on a board whose charger status pin does not reach the SoC
enum class ChargerLine : uint8_t { Unread, Charging, Released };

struct BatterySample {
    uint16_t divider_mv;
    bool external_power;
    ChargerLine charger{ChargerLine::Unread};
};

}  // namespace skyblip::events

#endif
