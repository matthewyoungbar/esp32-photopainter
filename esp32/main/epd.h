#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define EPD_WIDTH 800
#define EPD_HEIGHT 480
#define EPD_FRAME_SIZE (EPD_WIDTH * EPD_HEIGHT / 2)

// Pixel codes for the panel's inks (Waveshare EPD_7in3e).
typedef enum {
    EPD_BLACK = 0x0,
    EPD_WHITE = 0x1,
    EPD_YELLOW = 0x2,
    EPD_RED = 0x3,
    EPD_BLUE = 0x5,
    EPD_GREEN = 0x6,
} epd_color_t;

// Driver for the PhotoPainter's 7.3" Spectra 6 panel. The panel supply must
// already be on (see pmic.h).
esp_err_t epd_init(void);

// Shows a frame and blocks until the refresh finishes (about 20-30 s). The
// frame is what the backend produces: EPD_FRAME_SIZE bytes, row-major, 4 bits
// per pixel, high nibble = left pixel.
esp_err_t epd_display(const uint8_t *frame, size_t len);

// Puts the panel controller in deep sleep. The image stays visible. Only a
// hardware reset (reboot, then epd_init) wakes the panel again.
esp_err_t epd_sleep(void);
