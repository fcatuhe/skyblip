#include "doctest/doctest.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "test/support/glass_text.h"

using namespace skyblip;
using namespace skyblip::go;

TEST_CASE("no tx mark: plain NO TX, reversed in the top-left corner, above kOneLineMarkEndY") {
    for (const timing::NoTx reason :
         {timing::NoTx::Address, timing::NoTx::Radio, timing::NoTx::Gnss, timing::NoTx::Fix,
          timing::NoTx::Utc, timing::NoTx::Pps, timing::NoTx::Held}) {
        Glass glass;
        glass.clear(true);
        draw_no_tx(glass, reason);
        CHECK(reads_at(glass, kNoTxMargin, kNoTxMargin, kNoTxWord, 1, false));
        const int right = kNoTxMargin + text_width(kNoTxWord, 1);
        CHECK(glass.get_pixel(kNoTxMargin - kNoTxPad, kNoTxMargin - kNoTxPad));
        CHECK(glass.get_pixel(right + kNoTxPad - 1, kNoTxMargin));
        CHECK_FALSE(glass.get_pixel(right + kNoTxPad, kNoTxMargin));
        CHECK_FALSE(glass.get_pixel(kNoTxMargin, kOneLineMarkEndY));
        CHECK_FALSE(glass.get_pixel(kGlassWidth / 2, kNoTxMargin));
    }
}

TEST_CASE("no tx mark: radar 2x NO TX fits inside 58x18 and leaves the to-scale ring untouched") {
    for (const timing::NoTx reason :
         {timing::NoTx::Address, timing::NoTx::Radio, timing::NoTx::Gnss, timing::NoTx::Fix,
          timing::NoTx::Utc, timing::NoTx::Pps, timing::NoTx::Held}) {
        Glass glass;
        glass.clear(true);
        draw_radar_no_tx(glass, reason);
        CHECK(reads_at(glass, kNoTxPad, 2, "NO", 2, false));
        CHECK(reads_at(glass, 34, 2, "TX", 2, false));
        for (int y = kRadarNoTxHeight; y < kRadarNoTxHeight + 12; y++)
            for (int x = 0; x < kRadarNoTxWidth; x++) CHECK_FALSE(glass.get_pixel(x, y));
        for (int y = 0; y < kRadarNoTxHeight; y++) {
            for (int x = 0; x < kRadarNoTxWidth; x++) {
                if (!glass.get_pixel(x, y)) continue;
                const int64_t half_x = 2 * x + 1 - kGlassWidth;
                const int64_t half_y = 2 * y + 1 - kGlassWidth;
                const int64_t d2 = half_x * half_x + half_y * half_y;
                CHECK(d2 > 4 * 92 * 92);
            }
        }
    }
}

TEST_CASE("no tx mark: a Go that transmits wears no mark") {
    Glass glass;
    glass.clear(true);
    draw_no_tx(glass, timing::NoTx::None);
    draw_radar_no_tx(glass, timing::NoTx::None);
    for (int y = 0; y < 28; y++)
        for (int x = 0; x < 64; x++) CHECK_FALSE(glass.get_pixel(x, y));
}
