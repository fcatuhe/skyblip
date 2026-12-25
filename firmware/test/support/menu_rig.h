#ifndef SKYBLIP_TEST_SUPPORT_MENU_RIG_H
#define SKYBLIP_TEST_SUPPORT_MENU_RIG_H

#include <cstddef>
#include <cstdint>

#include "core/timing/durable_write.h"
#include "doctest/doctest.h"
#include "products/common/prompt_answer.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/glass_text.h"
#include "test/support/menu_route.h"
#include "test/support/product_rig.h"
#include "test/support/stored_settings.h"

using namespace skyblip;

namespace {

constexpr uint32_t kAnswerSettleMs = common::PromptAnswer::kAnswerSettleMs;

inline void settle(Rig& rig) { rig.run_for(kAnswerSettleMs + 200); }

inline void push_fix(Rig& rig, int32_t speed_mm_s, int32_t altitude_msl_m) {
    gnss::GnssSolution solution{};
    solution.fix_valid = true;
    solution.speed_mm_s = speed_mm_s;
    solution.speed_valid = true;
    solution.track_valid = true;
    solution.altitude_msl_mm = altitude_msl_m * 1000;
    solution.sentences = 1;
    rig.product.bus().gnss.push(solution);
}

inline void open_menu(Rig& rig) {
    rig.press();
    REQUIRE(rig.product.screen().mode() == go::Mode::Menu);
    settle(rig);
}

inline void move(Rig& rig) {
    rig.tap();
    settle(rig);
}

inline void change(Rig& rig) {
    rig.press();
    rig.run_for(200);
    settle(rig);
}

inline void run_past_the_write_settle(Rig& rig) {
    rig.run_for(timing::DurableWriteWindow::kSettleMs + 1000);
}

inline void walk_to(Rig& rig, go::MenuRow row) {
    const go::MenuEditor& editor = rig.product.screen().editor();
    for (int i = 0; i < editor.menu(rig.product.settings()).row_count; i++) {
        if (rig.product.screen().menu_focus() == row) break;
        move(rig);
    }
    REQUIRE(rig.product.screen().menu_focus() == row);
}

inline void open_submenu(Rig& rig, go::Submenu submenu) {
    const go::MenuEditor& editor = rig.product.screen().editor();
    if (editor.submenu() == submenu) return;
    REQUIRE(editor.submenu() == go::Submenu::None);
    if (submenu == go::Submenu::Setup) {
        walk_to(rig, go::MenuRow::Setup);
        change(rig);
        return;
    }
    walk_to(rig, go::MenuRow::Aircraft);
    change(rig);
    if (submenu == go::Submenu::AircraftList) return;
    for (int i = 0;
         i < go::kAircraftCeiling && editor.focus_index() != rig.product.settings().in_use(); i++)
        move(rig);
    change(rig);
    REQUIRE(editor.submenu() == go::Submenu::AircraftEditor);
}

inline void focus_on(Rig& rig, go::MenuRow row) {
    open_submenu(rig, go::submenu_holding(row));
    walk_to(rig, row);
}

inline bool glass_reads(Rig& rig, const char* text, int scale, bool ink = true) {
    return reads_glass(rig.product.screen().framebuffer(), text, scale, ink);
}

inline bool stored_settings(Rig& rig, go::Settings& out) {
    return stored_go_settings(rig.platform.key_value(), out);
}

}

#endif
