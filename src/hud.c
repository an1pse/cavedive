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
#define RING_SIZE 15 // the square around the crosshair that fills up while digging
#define RING_THICKNESS 1

#define FUEL_CELLS 6
#define DARK_CELLS 5
#define DARK_TOP_PERCENT 22 // of the screen height
#define EMPTY_ALPHA 0.2f

static const vec4s FUEL_COLOR      = { 255 / 255.0f, 180 / 255.0f, 90 / 255.0f, 1.0f };
static const vec4s COUNT_COLOR     = { 242 / 255.0f, 234 / 255.0f, 216 / 255.0f, 1.0f };
static const vec4s DARK_COLOR      = { 159 / 255.0f, 199 / 255.0f, 255 / 255.0f, 1.0f };
static const vec4s CROSSHAIR_COLOR = { 1.0f, 1.0f, 1.0f, 0.8f };
static const vec4s BLOCKED_COLOR   = { 1.0f, 70 / 255.0f, 50 / 255.0f, 1.0f };
static const vec4s RING_EMPTY      = { 1.0f, 1.0f, 1.0f, 0.25f };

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

// The part of a square ring between two distances along it, clockwise from its top left corner. No pixel is drawn twice.
static void ring_draw(int left, int top, int size, int thickness, int from, int to, vec4s color) {
    const int side = size - thickness; // each side leaves its last corner to the next one
    for (int i = 0; i < 4; ++i) {
        int a = from - i * side, b = to - i * side;
        if (a < 0) a = 0;
        if (b > side) b = side;
        if (a >= b) continue;
        switch (i) {
        case 0: ui_rect(left + a, top, b - a, thickness, color); break;
        case 1: ui_rect(left + side, top + a, thickness, b - a, color); break;
        case 2: ui_rect(left + size - b, top + side, b - a, thickness, color); break;
        case 3: ui_rect(left, top + size - b, thickness, b - a, color); break;
        }
    }
}

static void crosshair_draw(crosshair_state c, int px_w, int px_h, int s) {
    const vec4s color = c.kind == CROSSHAIR_BLOCKED ? BLOCKED_COLOR : CROSSHAIR_COLOR;
    int size = CROSSHAIR_SIZE * s, thickness = CROSSHAIR_THICKNESS * s;
    int left = (px_w - size) / 2, top = (px_h - size) / 2, arm = (size - thickness) / 2;
    // The upright is in two halves: overlapping the bar would make the centre brighter.
    ui_rect(left, top + arm, size, thickness, color);
    ui_rect(left + arm, top, thickness, arm, color);
    ui_rect(left + arm, top + arm + thickness, thickness, arm, color);

    if (c.kind != CROSSHAIR_DIGGING) return;
    const int gap = (RING_SIZE - CROSSHAIR_SIZE) / 2 * s;
    const int ring = RING_SIZE * s, ring_thickness = RING_THICKNESS * s, length = 4 * (ring - ring_thickness);
    const int filled = (int)(c.progress * length);
    ring_draw(left - gap, top - gap, ring, ring_thickness, 0, filled, CROSSHAIR_COLOR);
    ring_draw(left - gap, top - gap, ring, ring_thickness, filled, length, RING_EMPTY);
}

extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h) {
    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;

    ui_begin(px_w, px_h);

    int x = INSET * s, y = px_h - (INSET + CELL_H) * s;
    float fuel_max = game_fuel_max(g); // 0 without the lantern
    cells_draw(x, y, s, FUEL_CELLS, fuel_max > 0 ? g->fuel / fuel_max : 0, FUEL_COLOR);
    char count[32];
    snprintf(count, sizeof count, "%d/%d", g->carried, game_capacity(g));
    ui_text(x + (FUEL_CELLS * CELL_STEP + COUNT_GAP) * s, y, s, count, COUNT_COLOR);

    crosshair_draw(crosshair, px_w, px_h, s);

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
