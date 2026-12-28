#ifndef SKYBLIP_UI_CANVAS_H
#define SKYBLIP_UI_CANVAS_H

#include <cstddef>
#include <cstdint>

namespace skyblip::ui {

constexpr int kCharacterWidth = 5;
constexpr int kCharacterHeight = 7;
constexpr int kCellWidth = 6;

template <typename Visit>
void walk_line(int x0, int y0, int x1, int y1, Visit&& visit) {
    const int delta_x = x1 > x0 ? x1 - x0 : x0 - x1;
    const int delta_y = y1 > y0 ? y1 - y0 : y0 - y1;
    const int step_x = x0 < x1 ? 1 : -1;
    const int step_y = y0 < y1 ? 1 : -1;
    int error = delta_x - delta_y;
    for (;;) {
        visit(x0, y0);
        if (x0 == x1 && y0 == y1) return;
        const int doubled_error = 2 * error;
        if (doubled_error > -delta_y) {
            error -= delta_y;
            x0 += step_x;
        }
        if (doubled_error < delta_x) {
            error += delta_x;
            y0 += step_y;
        }
    }
}

class Canvas {
   public:
    Canvas(uint8_t* data, int width, int height)
        : data_(data), width_(width), height_(height), stride_((width + 7) / 8) {}

    int width() const { return width_; }
    int height() const { return height_; }
    size_t bytes() const { return static_cast<size_t>(stride_) * static_cast<size_t>(height_); }

    void clear(bool white = true);
    void set_pixel(int x, int y, bool black);
    bool get_pixel(int x, int y) const;

    void horizontal_line(int x, int y, int width, bool black);
    void vertical_line(int x, int y, int height, bool black);
    void line(int x0, int y0, int x1, int y1, bool black);
    void rectangle(int x, int y, int width, int height, bool black, bool fill = false);
    void circle(int centre_x, int centre_y, int radius, bool black, bool fill = false);
    void rounded_rectangle(int x, int y, int width, int height, int radius, bool black,
                           bool fill = false, int stroke = 1);

    int draw_character(int x, int y, char character, bool black, int scale = 1);
    int draw_text(int x, int y, const char* text, bool black, int scale = 1);

    const uint8_t* data() const { return data_; }
    uint8_t* data() { return data_; }
    int count_black() const;

   private:
    uint8_t* data_;
    int width_;
    int height_;
    int stride_;
};

template <int Width, int Height>
class Bitmap : public Canvas {
   public:
    static constexpr int kWidth = Width;
    static constexpr int kHeight = Height;
    static constexpr int kStride = (Width + 7) / 8;
    static constexpr size_t kBytes = static_cast<size_t>(kStride) * static_cast<size_t>(Height);

    Bitmap() : Canvas(store_, Width, Height) {}
    Bitmap(const Bitmap& other) : Canvas(store_, Width, Height) { assign(other); }
    Bitmap& operator=(const Bitmap& other) {
        if (this != &other) assign(other);
        return *this;
    }

   private:
    void assign(const Bitmap& other) {
        for (size_t i = 0; i < kBytes; i++) store_[i] = other.store_[i];
    }

    uint8_t store_[kBytes]{};
};

}

#endif
