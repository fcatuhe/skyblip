#ifndef SKYBLIP_BOARDS_T_BEAM_SUPREME_GLASS_H
#define SKYBLIP_BOARDS_T_BEAM_SUPREME_GLASS_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "hardware/parts/sh1106/sh1106.h"
#include "ports/display.h"
#include "ui/canvas.h"

namespace skyblip::boards::t_beam_supreme {

struct PanelPixel {
    int column;
    int row;
};

// TODO: fc 25dec26 the end of the panel that is up, until a board stands on its mast
constexpr PanelPixel panel_pixel(int upright_x, int upright_y) {
    return {upright_y, parts::Sh1106::kRows - 1 - upright_x};
}

class Glass : public ports::Display {
   public:
    static constexpr int kUprightWidth = parts::Sh1106::kRows;
    static constexpr int kUprightHeight = parts::Sh1106::kColumns;

    explicit Glass(parts::Sh1106& panel) : panel_(panel) {}

    void present(const ui::Canvas& canvas, ports::Refresh, uint32_t) override {
        framebuffer_.fill(0);
        const int width = std::min(canvas.width(), kUprightWidth);
        const int height = std::min(canvas.height(), kUprightHeight);
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                if (canvas.get_pixel(x, y)) light(panel_pixel(x, y));
        (void)panel_.present(framebuffer_.data());
    }

    void power_off() override { (void)panel_.sleep(); }
    void power_on() override { (void)panel_.wake(); }

    void set_backlight(ports::Backlight level) override {
        const bool bright = level == ports::Backlight::Medium || level == ports::Backlight::High;
        (void)panel_.set_contrast(bright ? parts::Sh1106::kContrastNormal
                                         : parts::Sh1106::kContrastDimmed);
    }

   private:
    void light(PanelPixel pixel) {
        const int at = pixel.row / 8 * parts::Sh1106::kColumns + pixel.column;
        framebuffer_[static_cast<size_t>(at)] |= static_cast<uint8_t>(1 << (pixel.row % 8));
    }

    parts::Sh1106& panel_;
    std::array<uint8_t, parts::Sh1106::kFramebufferBytes> framebuffer_{};
};

}

#endif
