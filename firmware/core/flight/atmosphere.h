#ifndef SKYBLIP_CORE_FLIGHT_ATMOSPHERE_H
#define SKYBLIP_CORE_FLIGHT_ATMOSPHERE_H

#include <cstdint>
#include <optional>

namespace skyblip::flight {

constexpr uint32_t kIsaSeaLevelPa = 101325;
constexpr int16_t kIsaSeaLevelDeciCelsius = 150;

int32_t pressure_to_altitude_mm(uint32_t pressure_mpa);
int32_t pressure_to_altitude_cm(uint32_t pressure_pa);

uint32_t altitude_mm_to_pressure_mpa(int32_t altitude_mm);

std::optional<uint32_t> qnh_mpa(uint32_t station_pressure_mpa, int32_t altitude_msl_mm);

constexpr uint32_t kClimbWindowFloorMs = 500;
constexpr uint32_t kClimbWindowCeilingMs = 10000;

bool climb_mm_s_from_altitude(int32_t altitude_mm_now, int32_t altitude_mm_then,
                              uint32_t elapsed_ms, int32_t& out_mm_s);

class ClimbWindow {
   public:
    explicit constexpr ClimbWindow(uint32_t window_ms) : window_ms_(window_ms) {}

    bool observe(int32_t altitude_mm, uint32_t at_ms, int32_t& out_mm_s);
    void reset() { count_ = 0; }

   private:
    struct Height {
        int32_t altitude_mm{0};
        uint32_t at_ms{0};
    };
    static constexpr int kHeights = 8;
    static constexpr uint32_t kClimbWindowSlackMs = 125;

    Height heights_[kHeights]{};
    int newest_{0};
    int count_{0};
    uint32_t window_ms_;
};

}

#endif
