#include "canvas.h"

#include <stdlib.h>
#include <string.h>

#include "esp_check.h"

static const char *TAG = "canvas";

esp_err_t canvas_create(canvas_t *c, const uint8_t *background, size_t len, canvas_orientation_t orientation)
{
    ESP_RETURN_ON_FALSE(len == EPD_FRAME_SIZE, ESP_ERR_INVALID_SIZE, TAG,
                        "background is %u bytes, want %u", (unsigned)len, (unsigned)EPD_FRAME_SIZE);
    c->pixels = malloc(EPD_FRAME_SIZE);
    ESP_RETURN_ON_FALSE(c->pixels, ESP_ERR_NO_MEM, TAG, "no memory for a %u byte frame",
                        (unsigned)EPD_FRAME_SIZE);
    memcpy(c->pixels, background, EPD_FRAME_SIZE);
    c->orientation = orientation;
    return ESP_OK;
}

int canvas_width(const canvas_t *c)
{
    return c->orientation == CANVAS_PORTRAIT ? EPD_HEIGHT : EPD_WIDTH;
}

int canvas_height(const canvas_t *c)
{
    return c->orientation == CANVAS_PORTRAIT ? EPD_WIDTH : EPD_HEIGHT;
}

void canvas_free(canvas_t *c)
{
    free(c->pixels);
    c->pixels = NULL;
}

void canvas_set_pixel(canvas_t *c, int x, int y, epd_color_t color)
{
    if (x < 0 || y < 0 || x >= canvas_width(c) || y >= canvas_height(c)) {
        return;
    }
    if (c->orientation == CANVAS_PORTRAIT) {
        // Viewer (x, y) is panel (EPD_WIDTH - 1 - y, x).
        const int px = EPD_WIDTH - 1 - y;
        y = x;
        x = px;
    }
    // Two pixels per byte; the high nibble is the left one.
    uint8_t *b = &c->pixels[(y * EPD_WIDTH + x) / 2];
    *b = (x & 1) ? (uint8_t)((*b & 0xF0) | color) : (uint8_t)((*b & 0x0F) | color << 4);
}

void canvas_fill_rect(canvas_t *c, int x, int y, int w, int h, epd_color_t color)
{
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            canvas_set_pixel(c, px, py, color);
        }
    }
}

void canvas_fill_round_rect(canvas_t *c, int x, int y, int w, int h, int radius, epd_color_t color)
{
    for (int py = 0; py < h; py++) {
        // How far the corner curve pushes this row inwards.
        int dy = 0;
        if (py < radius) {
            dy = radius - py;
        } else if (py >= h - radius) {
            dy = py - (h - radius - 1);
        }
        int inset = 0;
        while (inset < radius && (radius - inset) * (radius - inset) + dy * dy > radius * radius) {
            inset++;
        }
        canvas_fill_rect(c, x + inset, y + py, w - 2 * inset, 1, color);
    }
}

void canvas_draw_mask(canvas_t *c, int x, int y, const uint8_t *rows, int w, int h, int scale,
                      epd_color_t color)
{
    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            if (rows[row] & (0x80 >> col)) {
                canvas_fill_rect(c, x + col * scale, y + row * scale, scale, scale, color);
            }
        }
    }
}
