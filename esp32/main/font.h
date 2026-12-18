#pragma once

#include "canvas.h"

// A small 7-pixel-tall bitmap font, drawn at an integer scale. It has only
// what the overlay needs: digits, ". - % C F", space, and FONT_DEGREE.

#define FONT_HEIGHT 7
#define FONT_DEGREE "\xb0" // degree sign; keep it a separate string literal,
                           // since "\xb0F" would parse as one escape

// Draws text with its top left corner at (x, y); returns the x after it.
// Characters the font lacks are skipped.
int font_draw(canvas_t *c, int x, int y, const char *text, int scale, epd_color_t color);

// Width in pixels that font_draw would use.
int font_width(const char *text, int scale);
