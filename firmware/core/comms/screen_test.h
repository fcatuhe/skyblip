#ifndef SKYBLIP_CORE_COMMS_SCREEN_TEST_H
#define SKYBLIP_CORE_COMMS_SCREEN_TEST_H

#include <cstdint>

namespace skyblip::comms {

enum class ScreenTestStep : uint8_t {
    None,
    Electrical,
    Stock,
    Held,
    Split,
    Vcom,
    Lilygo,
    Reink,
    Reink5
};

constexpr int kScreenTestDrives =
    static_cast<int>(ScreenTestStep::Reink5) - static_cast<int>(ScreenTestStep::Stock) + 1;

}

#endif
