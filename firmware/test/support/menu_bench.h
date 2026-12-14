#ifndef SKYBLIP_TEST_SUPPORT_MENU_BENCH_H
#define SKYBLIP_TEST_SUPPORT_MENU_BENCH_H

#include <cstdint>

#include "doctest/doctest.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/settings.h"
#include "test/support/menu_route.h"

namespace skyblip::go {

inline MenuValues default_menu_values() {
    MenuValues values;
    values.settings = go::defaults();
    return values;
}

struct Bench {
    MenuEditor editor;
    MenuValues values{default_menu_values()};
    uint32_t now_ms{1000};
    Page page{Page::Radar};

    explicit Bench(Page on = Page::Radar) : page(on) { editor.enter(on, now_ms); }

    MenuAction run(uint32_t for_ms) {
        MenuAction seen = MenuAction::None;
        for (uint32_t i = 0; i < for_ms; i += 10) {
            now_ms += 10;
            MenuValues next;
            const MenuAction action = editor.tick(now_ms, values, next);
            if (action == MenuAction::Changed || action == MenuAction::Light ||
                action == MenuAction::Use)
                values = next;
            values.aircraft = editor.edited(values.settings);
            if (action != MenuAction::None) seen = action;
        }
        return seen;
    }

    MenuAction move() {
        editor.pad(now_ms);
        return run(100);
    }

    MenuAction change() {
        editor.button(now_ms);
        return run(100);
    }

    int rows() const { return editor.menu(values.settings).row_count; }

    MenuRow focus() const { return editor.focus(values.settings); }

    void open(Submenu submenu) {
        if (editor.submenu() == submenu) return;
        REQUIRE(editor.submenu() == Submenu::None);
        if (submenu == Submenu::Setup) {
            walk_to(MenuRow::Setup);
            REQUIRE(change() == MenuAction::Moved);
            return;
        }
        walk_to(MenuRow::Aircraft);
        REQUIRE(change() == MenuAction::Moved);
        if (submenu == Submenu::AircraftList) return;
        while (editor.focus_index() != values.settings.in_use()) move();
        REQUIRE(change() == MenuAction::Moved);
        REQUIRE(editor.submenu() == Submenu::AircraftEditor);
    }

    void focus_on(MenuRow row) {
        open(submenu_holding(row));
        walk_to(row);
    }

    MenuAction type(const char* digits) {
        MenuAction last = MenuAction::None;
        for (int i = 0; digits[i] != 0; i++) {
            while (editor.text()[editor.cursor()] != digits[i]) move();
            last = change();
        }
        return last;
    }

    void walk_to(MenuRow row) {
        for (int i = 0; i < rows() && focus() != row; i++) move();
        REQUIRE(focus() == row);
    }
};

}

#endif
