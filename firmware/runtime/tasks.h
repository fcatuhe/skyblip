#ifndef SKYBLIP_RUNTIME_TASKS_H
#define SKYBLIP_RUNTIME_TASKS_H

#include <cstdint>

namespace skyblip::runtime {

// TODO: fc 21nov26 the radio thread's two figures belong to hardware/, but sealed zephyr/rf.h names
// them here until ADS-L's next version
enum class TaskPriority : uint8_t {
    Rf = 5,
};

constexpr uint32_t kServicePassCeilingMs = 10;
constexpr uint32_t kServiceRestCeilingMs = 1000;
constexpr uint32_t kServicePassFloorMs = 2;
constexpr uint32_t kServiceSilenceCeilingMs = 5000;
static_assert(kServiceRestCeilingMs < kServiceSilenceCeilingMs,
              "a loop with nothing due still ticks every service inside its silence ceiling");

constexpr uint32_t kRadioRxSilenceCeilingMs = 30000;

}

#endif
