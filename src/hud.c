#include <math.h>
#include <stdio.h>
#include "gfx.h"

// Sizes are in font pixels; the HUD's scale turns them into whole screen pixels.
#define MIN_SCALE 2
#define SCREEN_FONT_PIXELS 270 // screen height in font pixels, above the minimum scale
#define INSET 6
#define CELL_W 5
#define CELL_H 7 // as tall as a glyph
#define CELL_STEP (CELL_W + 1)
#define COUNT_GAP 3 // between the fuel bar and the carried count
#define DARK_GAP 3 // between DARK and its cells
#define CROSSHAIR_SIZE 9
#define CROSSHAIR_THICKNESS 1

#define FUEL_CELLS 6
#define DARK_CELLS 5
#define DARK_TOP_PERCENT 22 // of the screen height
#define EMPTY_ALPHA 0.2f

static const vec4s FUEL_COLOR      = { 255 / 255.0f, 180 / 255.0f, 90 / 255.0f, 1.0f };
static const vec4s COUNT_COLOR     = { 242 / 255.0f, 234 / 255.0f, 216 / 255.0f, 1.0f };
static const vec4s DARK_COLOR      = { 159 / 255.0f, 199 / 255.0f, 255 / 255.0f, 1.0f };
static const vec4s CROSSHAIR_COLOR = { 1.0f, 1.0f, 1.0f, 0.8f };

// Rounds up, so anything above zero shows a cell, but ignores float error just above a whole number.
static int filled_cells(float fraction, int cells) {
    if (!(fraction > 0)) return 0;
    int n = (int)ceilf(fraction * cells - 0.001f);
    return n < 1 ? 1 : n > cells ? cells : n;
}

static void cells_draw(int x, int y, int s, int cells, float fraction, vec4s color) {
    int filled = filled_cells(fraction, cells);
    for (int i = 0; i < cells; ++i) {
        if (i == filled) color.w = EMPTY_ALPHA;
        ui_rect(x + i * CELL_STEP * s, y, CELL_W * s, CELL_H * s, color);
    }
}

extern void hud_draw(const game_state *g, int px_w, int px_h) {
    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;

    ui_begin(px_w, px_h);

    int x = INSET * s, y = px_h - (INSET + CELL_H) * s;
    cells_draw(x, y, s, FUEL_CELLS, g->fuel / game_fuel_max(g), FUEL_COLOR);
    char count[32];
    snprintf(count, sizeof count, "%d/%d", g->carried, game_capacity(g));
    ui_text(x + (FUEL_CELLS * CELL_STEP + COUNT_GAP) * s, y, s, count, COUNT_COLOR);

    int size = CROSSHAIR_SIZE * s, thickness = CROSSHAIR_THICKNESS * s;
    int left = (px_w - size) / 2, top = (px_h - size) / 2, middle = (size - thickness) / 2;
    ui_rect(left, top + middle, size, thickness, CROSSHAIR_COLOR);
    ui_rect(left + middle, top, thickness, size, CROSSHAIR_COLOR);

    if (g->fuel <= 0 && g->dark < 1) {
        const char *label = "DARK";
        int label_w = (int)ui_text_width(label, s) + DARK_GAP * s;
        int width = label_w + (DARK_CELLS * CELL_STEP - 1) * s;
        x = (px_w - width) / 2;
        y = px_h * DARK_TOP_PERCENT / 100;
        ui_text(x, y, s, label, DARK_COLOR);
        cells_draw(x + label_w, y, s, DARK_CELLS, g->dark, DARK_COLOR);
    }

    ui_end(0);
}
