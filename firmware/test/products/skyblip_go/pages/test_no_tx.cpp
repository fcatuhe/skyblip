#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "test/support/glass_text.h"

using namespace skyblip;
using namespace skyblip::go;

TEST_CASE("no tx mark: NO TX over its reason, reversed in the top-left corner, above y=21") {
    for (const timing::NoTx reason :
         {timing::NoTx::Radio, timing::NoTx::Gnss, timing::NoTx::Fix, timing::NoTx::Utc,
          timing::NoTx::Pps, timing::NoTx::Address}) {
        Glass glass;
        glass.clear(true);
        draw_no_tx(glass, reason);
        CHECK(reads_at(glass, kNoTxMargin, kNoTxTallTextY, kNoTxWord, 1, false));
        CHECK(reads_at(glass, kNoTxMargin, kNoTxReasonY, timing::to_string(reason), 1, false));
        CHECK(glass.get_pixel(kNoTxMargin - kNoTxPad, kNoTxTallTop));
        CHECK_FALSE(glass.get_pixel(kNoTxMargin, 20));
        CHECK_FALSE(glass.get_pixel(kGlassWidth / 2, kNoTxMargin));
    }
}

TEST_CASE("no tx mark: the widest reason sits whole inside its reversed patch") {
    Glass glass;
    glass.clear(true);
    draw_no_tx(glass, timing::NoTx::Address);
    REQUIRE(std::string(timing::to_string(timing::NoTx::Address)).size() == 7);
    const int right = kNoTxMargin + text_width("ADDRESS", 1);
    CHECK(reads_at(glass, kNoTxMargin, kNoTxReasonY, "ADDRESS", 1, false));
    CHECK(glass.get_pixel(right + kNoTxPad - 1, kNoTxReasonY));
    CHECK_FALSE(glass.get_pixel(right + kNoTxPad, kNoTxReasonY));
    for (const timing::NoTx reason : {timing::NoTx::Radio, timing::NoTx::Gnss, timing::NoTx::Fix,
                                      timing::NoTx::Utc, timing::NoTx::Pps})
        CHECK(std::string(timing::to_string(reason)).size() <= 7);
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
        CHECK(reads_at(glass, kNoTxPad, kRadarNoTxHeight + 1, timing::to_string(reason), 1, false));
        for (int y = 0; y < kRadarNoTxHeight + kRadarNoTxTierHeight; y++) {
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

TEST_CASE("no tx mark: GNSS faults name GPS OFF when silent and SIGNAL when blind") {
    CHECK(std::string(no_tx_word(timing::NoTx::Gnss, gnss::Stage::Silent)) == "GPS OFF");
    CHECK(std::string(no_tx_word(timing::NoTx::Gnss, gnss::Stage::Fixed)) == "GNSS");
    CHECK(std::string(no_tx_word(timing::NoTx::Fix, gnss::Stage::Blind)) == "SIGNAL");
    CHECK(std::string(no_tx_word(timing::NoTx::Fix, gnss::Stage::Solving)) == "FIX");

    Glass silent;
    silent.clear(true);
    draw_no_tx(silent, timing::NoTx::Gnss, MarkLines::WordAndReason, gnss::Stage::Silent);
    CHECK(reads_at(silent, kNoTxMargin, kNoTxReasonY, "GPS OFF", 1, false));

    Glass blind;
    blind.clear(true);
    draw_no_tx(blind, timing::NoTx::Fix, MarkLines::WordAndReason, gnss::Stage::Blind);
    CHECK(reads_at(blind, kNoTxMargin, kNoTxReasonY, "SIGNAL", 1, false));
}
