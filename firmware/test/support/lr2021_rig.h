#ifndef SKYBLIP_TEST_SUPPORT_LR2021_RIG_H
#define SKYBLIP_TEST_SUPPORT_LR2021_RIG_H

#include <cstdint>

#include "hardware/parts/lr2021/lr2021.h"
#include "hardware/parts/lr2021/model.h"
#include "protocols/adsb/message.h"
#include "simulator/world/adsb_out.h"
#include "test/support/adsb_frames.h"

namespace skyblip {

inline parts::Lr2021 lr2021_for(models::Lr2021& chip) {
    return parts::Lr2021(chip, chip, chip, chip.busy_pin, chip.reset_pin, chip.irq_pin,
                         chip.irq_dio);
}

using simulator::adsb_air;
using simulator::AdsbAir;
using simulator::kAdsbPreambleAir;
using simulator::mode_s_air;

inline parts::Lr2021 lr2021_receiving(models::Lr2021& chip) {
    parts::Lr2021 radio = lr2021_for(chip);
    (void)radio.begin();
    (void)radio.start_receive();
    return radio;
}

inline uint32_t address_in(const uint8_t* frame) {
    adsb::Message message{};
    if (adsb::receive(frame, adsb::kFrameBytes, adsb::Reception{0, -70}, message) !=
        wire::Status::Ok)
        return 0;
    return message.address;
}

}

#endif
