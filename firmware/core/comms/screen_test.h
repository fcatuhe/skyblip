#ifndef SKYBLIP_CORE_COMMS_SCREEN_TEST_H
#define SKYBLIP_CORE_COMMS_SCREEN_TEST_H

#include <cstdint>

namespace skyblip::comms {

enum class ScreenTestStep : uint8_t { None, Electrical, Stock, Held, Split, Vcom, Lilygo };

}

#endif
