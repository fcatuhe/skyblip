#include "core/power/cutoff.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/installing.h"
#include "products/skyblip_go/pages/recovery.h"
#include "products/skyblip_go/services/screen.h"
#include "ui/widgets/wordmark.h"

namespace skyblip::go {

namespace {

constexpr BodyLine kParkedFlatCell[] = {{"BATTERY EMPTY"}};
constexpr BodyLine kParkedLowCell[] = {{"CHARGE THE"}, {"BATTERY"}};

}

void ScreenService::park(ParkFrame frame) {
    screen_test_.end(diagnostics::ScreenTestOutcome::Parked, last_tick_ms_);
    powered_ = false;
    park_frame_ = frame;
    if (!may_present_park_frame())
        park_ = ParkStep::Sleep;
    else
        park_ = worn_powered_off(frame) ? ParkStep::Frame : ParkStep::Wipe;
}

bool ScreenService::worn_powered_off(ParkFrame frame) {
    return frame != ParkFrame::Installing && frame != ParkFrame::Recovery;
}

void ScreenService::settle_park(uint32_t now_ms) {
    if (park_ == ParkStep::None) return;
    if (!panel_ready(now_ms)) return;
    if (park_ == ParkStep::Wipe) {
        park_ = ParkStep::Frame;
        paint_black(now_ms);
        return;
    }
    if (park_ == ParkStep::Frame) {
        park_ = ParkStep::Sleep;
        draw_park_frame(park_frame_);
        const ports::Refresh mode =
            worn_powered_off(park_frame_) ? ports::Refresh::Full : ports::Refresh::Partial;
        context_.roles.display.present(framebuffer_, mode, now_ms);
        panel_waiting_ = true;
        count_refresh(mode);
        cell_on_glass_ = park_frame_ == ParkFrame::FlatCell  ? power::CellOnGlass::Flat
                         : park_frame_ == ParkFrame::LowCell ? power::CellOnGlass::Low
                                                             : power::CellOnGlass::None;
        return;
    }
    sleep_panel(now_ms);
}

void ScreenService::sleep_panel(uint32_t now_ms) {
    screen_test_.end(diagnostics::ScreenTestOutcome::Parked, now_ms);
    powered_ = false;
    park_ = ParkStep::None;
    context_.roles.display.power_off();
    accrue_backlight(now_ms);
    set_backlight(ports::Backlight::Off);
}

void ScreenService::draw_park_frame(ParkFrame frame) {
    switch (frame) {
        case ParkFrame::Installing: draw_installing(framebuffer_); return;
        case ParkFrame::Recovery: draw_recovery(framebuffer_, recovery_path_); return;
        case ParkFrame::Blank: framebuffer_.clear(true); return;
        case ParkFrame::FlatCell: draw_parked_cell(kParkedFlatCell, 1); return;
        case ParkFrame::LowCell: draw_parked_cell(kParkedLowCell, 2); return;
        case ParkFrame::Wordmark:
        default:
            framebuffer_.clear(true);
            ui::draw_wordmark(framebuffer_, kGlassWidth / 2, kGlassHeight / 2);
            return;
    }
}

void ScreenService::draw_parked_cell(const BodyLine* said, int count) {
    framebuffer_.clear(true);
    ui::draw_wordmark(framebuffer_, kGlassWidth / 2, kGlassHeight / 2);
    const int wordmark_bottom = kGlassHeight / 2 + ui::wordmark_height() / 2;
    int y = wordmark_bottom + (kGlassHeight - wordmark_bottom - body_height(said, count)) / 2;
    for (int i = 0; i < count; i++) {
        framebuffer_.draw_text(centred_x(said[i].text, said[i].scale), y, said[i].text, true,
                               said[i].scale);
        y += line_pitch(said[i].scale);
    }
}

bool ScreenService::may_present_park_frame() const {
    if (thermal() == Thermal::Hold) return false;
    return power::may_refresh(context_.state.power.level, context_.state.power.supply_warned,
                              power::PanelRefresh::Park);
}

void ScreenService::park_for_install() { park(ParkFrame::Installing); }

void ScreenService::park_for_recovery(ports::RecoveryPath path) {
    recovery_path_ = path;
    park(ParkFrame::Recovery);
}

void ScreenService::park_for_stow() { park(ParkFrame::Blank); }

void ScreenService::park_for_off() { park(ParkFrame::Wordmark); }

void ScreenService::park_for_flat_cell() { park(ParkFrame::FlatCell); }

void ScreenService::park_for_low_cell() { park(ParkFrame::LowCell); }

}
