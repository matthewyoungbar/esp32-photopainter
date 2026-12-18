#pragma once

#include "canvas.h"
#include "shtc3.h"

// Draws a card in the bottom-left corner showing the temperature and
// humidity, in the units chosen in menuconfig (PhotoPainter display).
void overlay_draw_climate(canvas_t *c, const shtc3_reading_t *reading);
