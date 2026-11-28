#ifndef SKYBLIP_UI_WIDGETS_SKYSHIP_H
#define SKYBLIP_UI_WIDGETS_SKYSHIP_H

#include "ui/canvas.h"

namespace skyblip::ui {

constexpr int kSkyshipRowsToNose = 5;
constexpr int kSkyshipSpan = 24;
constexpr int kSkyshipRows = 16;

void draw_skyship(Canvas& canvas, int centre_x, int centre_y);

}

#endif
