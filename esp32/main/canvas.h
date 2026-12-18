#pragma once

#include <stddef.h>
#include <stdint.h>

#include "epd.h"
#include "esp_err.h"

// A full-screen frame in RAM to draw on, in the panel's format (see epd.h).
// Coordinates are as the viewer sees the screen: (0, 0) is the top left.
// Drawing outside the screen is clipped.

typedef struct {
    uint8_t *pixels; // EPD_FRAME_SIZE bytes
} canvas_t;

// Allocates a canvas holding a copy of background, an EPD_FRAME_SIZE frame.
esp_err_t canvas_create(canvas_t *c, const uint8_t *background, size_t len);
void canvas_free(canvas_t *c);

void canvas_set_pixel(canvas_t *c, int x, int y, epd_color_t color);
void canvas_fill_rect(canvas_t *c, int x, int y, int w, int h, epd_color_t color);
void canvas_fill_round_rect(canvas_t *c, int x, int y, int w, int h, int radius, epd_color_t color);

// Draws a 1-bit mask, each pixel scale x scale. rows holds h bytes, one per
// row; bit 7 is the leftmost column, so w is at most 8. Clear bits are left
// untouched.
void canvas_draw_mask(canvas_t *c, int x, int y, const uint8_t *rows, int w, int h, int scale,
                      epd_color_t color);
