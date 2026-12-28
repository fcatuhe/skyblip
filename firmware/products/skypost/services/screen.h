#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_SCREEN_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_SCREEN_H

#include <cstdint>
#include <optional>

#include "core/events/input.h"
#include "ports/display.h"
#include "products/skypost/pages/pages.h"
#include "products/skypost/state.h"
#include "ui/canvas.h"

namespace skyblip::skypost {

enum class ScreenLight : uint8_t { Bright = 0, Dimmed = 1, Asleep = 2 };

class ScreenService {
   public:
    static constexpr uint32_t kScreenDimSettleMs = 120000;
    static constexpr uint32_t kScreenSleepSettleMs = 600000;
    static constexpr uint32_t kRedrawPeriodMs = 1000;

    ScreenService(ports::Display* display, ui::Canvas& canvas)
        : display_(display), canvas_(canvas) {}

    void begin(uint32_t now_ms);
    void wake(uint32_t now_ms);
    void apply(const events::ContactEvent& event, uint32_t now_ms);
    void tick(uint32_t now_ms, const StationSnapshot& snapshot);
    void show_off(uint32_t now_ms, const StationSnapshot& snapshot);

    ScreenLight light() const { return light_; }
    pages::Page page() const { return page_; }
    PromptKind drawn_prompt() const { return drawn_prompt_; }
    bool presented() const { return display_ == nullptr || presented_; }

   private:
    void turn(ScreenLight light);
    void draw(uint32_t now_ms, const StationSnapshot& snapshot);

    ports::Display* display_;
    ui::Canvas& canvas_;
    ScreenLight light_{ScreenLight::Bright};
    pages::Page page_{pages::Page::Home};
    PromptKind drawn_prompt_{PromptKind::None};
    uint32_t pressed_ms_{0};
    std::optional<uint32_t> drawn_ms_{};
    bool presented_{false};
    bool down_{false};
};

}

#endif
