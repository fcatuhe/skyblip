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
    Reink5,
    LilygoFast,
    Rested
};

constexpr int kScreenTestDrives = 6;

}

#endif
