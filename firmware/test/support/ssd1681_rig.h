#ifndef SKYBLIP_TEST_SUPPORT_SSD1681_RIG_H
#define SKYBLIP_TEST_SUPPORT_SSD1681_RIG_H

#include "doctest/doctest.h"
#include "hardware/parts/ssd1681/model.h"
#include "hardware/parts/ssd1681/ssd1681.h"

namespace skyblip {

inline parts::Ssd1681 driver_for(models::Ssd1681& chip) {
    return parts::Ssd1681(chip, chip, chip, chip, chip.dc_pin, chip.reset_pin, chip.busy_pin);
}

inline parts::Ssd1681 turned_driver_for(models::Ssd1681& chip) {
    return parts::Ssd1681(chip, chip, chip, chip, chip.dc_pin, chip.reset_pin, chip.busy_pin,
                          nullptr, parts::GlassRotation::Degrees270);
}

inline void refresh_to_ready(parts::Ssd1681& driver, uint32_t issued_ms) {
    CHECK_FALSE(driver.ready(issued_ms));
    CHECK(driver.ready(issued_ms + parts::Ssd1681::kReadyAfterFullMs));
}

}

#endif
