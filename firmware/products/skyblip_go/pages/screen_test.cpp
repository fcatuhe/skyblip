#include "products/skyblip_go/pages/screen_test.h"

#include "core/util/format.h"

namespace skyblip::go {

namespace {
constexpr int kCounterScale = 4;
constexpr int kCounterDigits = 2;
constexpr int kVariantY = 154;
constexpr int kKeepStillY = 178;
constexpr int kVariantTextBytes = 24;
constexpr int kPressY = kScreenTestBlockY + 2 * kScreenTestBlockSide / 3 + 4;

int column_centre_x(const char* text, int scale) {
    return kScreenTestBlockX + kScreenTestBlockSide +
           (kGlassWidth - kScreenTestBlockX - kScreenTestBlockSide - text_width(text, scale)) / 2;
}
}

void draw_screen_test(ui::Canvas& canvas, const ScreenTestFrame& frame) {
    canvas.clear(true);
    draw_heading(canvas, kScreenTestTitle, Heading::Opened);
    canvas.rectangle(kScreenTestBlockX, kScreenTestBlockY, kScreenTestBlockSide,
                     kScreenTestBlockSide, true, true);

    char counter[kUint32Digits + 1]{};
    counter[format_unsigned(counter, static_cast<uint32_t>(frame.counter), kCounterDigits)] = 0;
    const int counter_x = column_centre_x(counter, kCounterScale);
    canvas.draw_text(counter_x, kScreenTestBlockY + kScreenTestBlockSide / 3, counter, true,
                     kCounterScale);
    if (frame.held)
        canvas.draw_text(column_centre_x(kScreenTestPress, kFrameScale), kPressY, kScreenTestPress,
                         true, kFrameScale);

    char variant[kVariantTextBytes]{};
    int written = format_unsigned(variant, static_cast<uint32_t>(frame.index));
    written += format_string(variant + written, "/");
    written += format_unsigned(variant + written, static_cast<uint32_t>(frame.count));
    written += format_string(variant + written, " ");
    written += format_string(variant + written, frame.name);
    variant[written] = 0;
    canvas.draw_text(centred_x(variant, kFrameScale), kVariantY, variant, true, kFrameScale);
    canvas.draw_text(centred_x(kScreenTestKeepStill, kFrameScale), kKeepStillY,
                     kScreenTestKeepStill, true, kFrameScale);
}

}
