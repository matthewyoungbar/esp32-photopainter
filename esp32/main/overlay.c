#include "overlay.h"

#include <stdio.h>

#include "font.h"
#include "sdkconfig.h"

#define MARGIN 20      // from the screen edges
#define PADDING 16     // inside the card
#define BORDER 3
#define RADIUS 12
#define TEXT_SCALE 4   // font pixels -> screen pixels: 7 px font is 28 px tall
#define ICON_SCALE 2
#define ICON_GAP 10    // between an icon and its value
#define ITEM_GAP 32    // between the temperature and humidity items

#define ICON_W 7
#define ICON_H 14 // * ICON_SCALE = text height

static const uint8_t THERMOMETER[ICON_H] = {
    0x38, // ..###..
    0x28, // ..#.#..
    0x28, // ..#.#..
    0x28, // ..#.#..
    0x28, // ..#.#..
    0x38, // ..###..
    0x38, // ..###..
    0x38, // ..###..
    0x38, // ..###..
    0x7C, // .#####.
    0xFE, // #######
    0xFE, // #######
    0x7C, // .#####.
    0x38, // ..###..
};

static const uint8_t DROPLET[ICON_H] = {
    0x10, // ...#...
    0x10, // ...#...
    0x38, // ..###..
    0x38, // ..###..
    0x7C, // .#####.
    0x7C, // .#####.
    0xFE, // #######
    0xFE, // #######
    0xFE, // #######
    0xFE, // #######
    0xFE, // #######
    0xFE, // #######
    0x7C, // .#####.
    0x38, // ..###..
};

typedef struct {
    const uint8_t *icon;
    epd_color_t icon_color;
    char text[16];
} item_t;

static int item_width(const item_t *item)
{
    return ICON_W * ICON_SCALE + ICON_GAP + font_width(item->text, TEXT_SCALE);
}

static int draw_item(canvas_t *c, int x, int y, const item_t *item)
{
    canvas_draw_mask(c, x, y, item->icon, ICON_W, ICON_H, ICON_SCALE, item->icon_color);
    x += ICON_W * ICON_SCALE + ICON_GAP;
    font_draw(c, x, y, item->text, TEXT_SCALE, EPD_BLACK);
    return x + font_width(item->text, TEXT_SCALE);
}

void overlay_draw_climate(canvas_t *c, const shtc3_reading_t *reading)
{
    item_t temp = {.icon = THERMOMETER, .icon_color = EPD_RED};
    item_t humidity = {.icon = DROPLET, .icon_color = EPD_BLUE};
#if CONFIG_PHOTOPAINTER_TEMP_FAHRENHEIT
    snprintf(temp.text, sizeof(temp.text), "%.1f" FONT_DEGREE "F", reading->temperature_c * 9.0f / 5.0f + 32.0f);
#else
    snprintf(temp.text, sizeof(temp.text), "%.1f" FONT_DEGREE "C", reading->temperature_c);
#endif
    snprintf(humidity.text, sizeof(humidity.text), "%.0f%%", reading->humidity_pct);

    const int content_w = item_width(&temp) + ITEM_GAP + item_width(&humidity);
    const int content_h = FONT_HEIGHT * TEXT_SCALE;
    const int card_w = content_w + 2 * (PADDING + BORDER);
    const int card_h = content_h + 2 * (PADDING + BORDER);
    const int card_x = MARGIN;
    const int card_y = canvas_height(c) - MARGIN - card_h;

    // A black card with a white one inside it makes the border.
    canvas_fill_round_rect(c, card_x, card_y, card_w, card_h, RADIUS, EPD_BLACK);
    canvas_fill_round_rect(c, card_x + BORDER, card_y + BORDER, card_w - 2 * BORDER, card_h - 2 * BORDER,
                           RADIUS - BORDER, EPD_WHITE);

    int x = card_x + BORDER + PADDING;
    const int y = card_y + BORDER + PADDING;
    x = draw_item(c, x, y, &temp) + ITEM_GAP;
    draw_item(c, x, y, &humidity);
}
