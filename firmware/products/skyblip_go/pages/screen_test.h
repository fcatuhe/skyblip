#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SCREEN_TEST_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SCREEN_TEST_H

#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/frame.h"

namespace skyblip::go {

constexpr const char* kScreenTestTitle = "SCREEN TEST";
constexpr const char* kScreenTestKeepStill = "KEEP IT STILL";
constexpr const char* kScreenTestPress = "PRESS";

struct ScreenTestFrame {
    int index{1};
    int count{1};
    const char* name{""};
    int counter{0};
    bool held{false};
};

constexpr int kScreenTestReferenceX = 4;
constexpr int kScreenTestReferenceY = 160;
constexpr int kScreenTestReferenceSide = 24;

constexpr int kScreenTestBlockX = kScreenTestReferenceX + kScreenTestReferenceSide + 4;
constexpr int kScreenTestBlockY = 40;
constexpr int kScreenTestBlockSide = 104;

void draw_screen_test(ui::Canvas& canvas, const ScreenTestFrame& frame);

}

#endif
