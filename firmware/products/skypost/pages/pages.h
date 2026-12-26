#ifndef SKYBLIP_PRODUCTS_SKYPOST_PAGES_PAGES_H
#define SKYBLIP_PRODUCTS_SKYPOST_PAGES_PAGES_H

#include <algorithm>
#include <cstdint>

#include "products/skypost/state.h"
#include "ui/canvas.h"

namespace skyblip::skypost::pages {

enum class Page : uint8_t {
    Home = 0,
    Qnh = 1,
    Power = 2,
    Network = 3,
    Radio = 4,
    Station = 5,
    Update = 6,
};

constexpr int kPageCount = 7;

constexpr Page next(Page page) {
    return static_cast<Page>((static_cast<int>(page) + 1) % kPageCount);
}

constexpr int kRowCharacters = 10;
constexpr int kMaxRows = 13;
constexpr int kMaxDividers = 3;

struct Upright {
    int scale;
    int row_height;
    int divider_height;
    int left;

    static constexpr Upright of(int width, int height) {
        constexpr int kDividerFloor = 2;
        const int room = height - kMaxDividers * kDividerFloor;
        const int row_height = room / kMaxRows;
        const int scale = std::max(1, std::min(width / (kRowCharacters * ui::kCellWidth),
                                               row_height / (ui::kCharacterHeight + 1)));
        const int text_width = (kRowCharacters * ui::kCellWidth - 1) * scale;
        return {scale, row_height, (height - kMaxRows * row_height) / kMaxDividers,
                (width - text_width) / 2};
    }
};

struct RowsUsed {
    int rows;
    int dividers;
    bool cut;

    constexpr bool fits() const { return !cut && rows <= kMaxRows && dividers <= kMaxDividers; }
};

RowsUsed render(ui::Canvas& canvas, Page page, const StationSnapshot& snapshot);

}

#endif
