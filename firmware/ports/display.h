#ifndef SKYBLIP_PORTS_DISPLAY_H
#define SKYBLIP_PORTS_DISPLAY_H

#include <cstdint>

namespace skyblip::ui {
class Canvas;
}

namespace skyblip::ports {

enum class Refresh : uint8_t { Full, Partial, Redrive };

enum class PanelDrive : uint8_t { Standard = 0, Held = 1 };

enum class Backlight : uint8_t { Off = 0, Low = 1, Medium = 2, High = 3 };

constexpr Backlight next_backlight(Backlight level) {
    switch (level) {
        case Backlight::Off: return Backlight::Low;
        case Backlight::Low: return Backlight::Medium;
        case Backlight::Medium: return Backlight::High;
        case Backlight::High: return Backlight::Off;
    }
    return Backlight::Off;
}

class Display {
   public:
    virtual ~Display() = default;
    virtual void present(const ui::Canvas& canvas, Refresh mode, uint32_t now_ms) = 0;
    virtual void paint_black(uint32_t) {}
    virtual bool ready(uint32_t) { return true; }
    virtual uint32_t ready_in_ms(uint32_t) const { return 0; }
    virtual bool rest(uint32_t) { return false; }
    virtual void power_off() = 0;
    virtual void power_on() {}
    virtual void set_backlight(Backlight) {}
    virtual void set_drive(PanelDrive) {}
};

}

#endif
