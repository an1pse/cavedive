#include <math.h>
#include <stdio.h>
#include "gfx.h"

// Sizes are in font pixels; the HUD's scale turns them into whole screen pixels.
#define MIN_SCALE 2
#define SCREEN_FONT_PIXELS 270 // screen height in font pixels, above the minimum scale
#define INSET 6
#define CELL_H 7 // as tall as a glyph
#define COUNT_GAP 4 // between the flame, the carried count, the lamps, the ladders and the beacons
// The plate that they stand on: a dark window in a rim of worn metal, whose ends are wide enough for a screw.
#define PLATE_H (CELL_H + 6)
#define PLATE_INSET 4
#define PLATE_END 5
#define PLATE_PAD 3
#define GLASS_W 5 // the lantern's glass
#define GLASS_H (FUEL_STEPS + 2)
#define FUEL_STEPS 6 // whole font pixels of flame inside it
#define ICON_W 4 // the lamp icon, as tall as a glyph
#define ICON_H CELL_H
#define ICON_GAP 1 // between an icon and its count
#define LADDER_ICON_SIZE 6 // square, on the same baseline
// The lamp icon shows only the flame and the post of the lamp's tile, in texels: whole ones at scale 2, two per font pixel.
#define ICON_TILE_X 4
#define ICON_TILE_Y 1
#define LADDER_ICON_TILE_X 2 // the ladder icon is its tile's two rails and the top three rungs
#define LADDER_ICON_TILE_Y 0
#define BEACON_ICON_W 4 // the beacon icon is the middle of tile 19, post and gem, as tall as a glyph
#define BEACON_ICON_TILE_X 4
#define BEACON_ICON_TILE_Y 1
#define ICON_TEXELS 2 // per font pixel
#define ICON_NUDGE (1 / 16.0f) // keeps pixel centres off the borders between texels at odd scales
#define CROSSHAIR_SIZE 9
#define CROSSHAIR_THICKNESS 1
#define RING_SIZE 15 // the square around the crosshair that fills up while digging
#define RING_THICKNESS 1

#define DARK_SCALE 2 // of its letters, times the HUD's
#define DARK_LAST 0.25f // the word pulses below this
#define DARK_PULSE 5.0f // radians per second
#define DARK_TOP_PERCENT 22 // of the screen height
#define DARK_OUT_ALPHA 0.25f // of a letter that has gone out

// The compass strip, centred at the top. All of it is drawn from compass_marks and compass_heading.
#define COMPASS_WIDTH_PERCENT 47 // of the screen width
#define COMPASS_BAND_H 11
#define COMPASS_TICK_STEP 15 // degrees
#define COMPASS_TICK_H 2
#define COMPASS_TALL_TICK_H 4 // every 45 degrees
#define COMPASS_LETTER_Y 3 // under the ticks
#define COMPASS_CENTRE_H 3
#define COMPASS_MARK_SIZE 7 // odd: a diamond is as wide as it is tall, with a point in the middle
#define COMPASS_ARROW_ZONE 4 // between the band and the markers, and under them: room for a vertical arrow
#define COMPASS_ARROW_GAP 1 // between a marker and its pin arrow

static const vec4s FUEL_COLOR      = { 255 / 255.0f, 180 / 255.0f, 90 / 255.0f, 1.0f };
static const vec4s COUNT_COLOR     = { 242 / 255.0f, 234 / 255.0f, 216 / 255.0f, 1.0f };
static const vec4s FULL_COLOR      = { 255 / 255.0f, 110 / 255.0f, 70 / 255.0f, 1.0f };
static const vec4s FLAME_TIP       = { 255 / 255.0f, 236 / 255.0f, 170 / 255.0f, 1.0f };
static const vec4s GLASS           = { 92 / 255.0f, 96 / 255.0f, 100 / 255.0f, 1.0f };
static const vec4s PLATE           = { 112 / 255.0f, 104 / 255.0f, 85 / 255.0f, 1.0f }; // dim, or it would outshine what it holds
static const vec4s PLATE_WINDOW    = { 14 / 255.0f, 13 / 255.0f, 12 / 255.0f, 1.0f };
static const vec4s ICON_TINT       = { 1.0f, 1.0f, 1.0f, 1.0f };
static const vec4s DARK_COLOR      = { 159 / 255.0f, 199 / 255.0f, 255 / 255.0f, 1.0f };
static const vec4s CROSSHAIR_COLOR = { 1.0f, 1.0f, 1.0f, 0.8f };
static const vec4s BLOCKED_COLOR   = { 1.0f, 70 / 255.0f, 50 / 255.0f, 1.0f };
static const vec4s RING_EMPTY      = { 1.0f, 1.0f, 1.0f, 0.25f };
static const vec4s COMPASS_BAND    = { 0.0f, 0.0f, 0.0f, 0.67f };
static const vec4s COMPASS_INK     = { 242 / 255.0f, 234 / 255.0f, 216 / 255.0f, 1.0f };
static const vec4s COMPASS_CENTRE  = { 255 / 255.0f, 180 / 255.0f, 90 / 255.0f, 1.0f };
static const vec4s MARK_OUTLINE    = { 0.0f, 0.0f, 0.0f, 0.85f };
static const vec4s MARK_MACHINE_BODY    = { 217 / 255.0f, 203 / 255.0f, 168 / 255.0f, 1.0f };
static const vec4s MARK_MACHINE_TOP     = { 93 / 255.0f, 255 / 255.0f, 154 / 255.0f, 1.0f };

// The part of a block's tile that starts at this texel, w by h font pixels large.
static vec4s icon_uv(block_type b, int tile_x, int tile_y, int w, int h) {
    const float texel_u = 1.0f / ATLAS_W, texel_v = 1.0f / ATLAS_H;
    vec4s tile = atlas_tile_uv(b - 1);
    float u = tile.x + (tile_x + ICON_NUDGE) * texel_u, v = tile.y + (tile_y + ICON_NUDGE) * texel_v;
    return (vec4s){ u, v, u + w * ICON_TEXELS * texel_u, v + h * ICON_TEXELS * texel_v };
}

// Rounds up, so anything above zero shows a cell, but ignores float error just above a whole number.
static int filled_cells(float fraction, int cells) {
    if (!(fraction > 0)) return 0;
    int n = (int)ceilf(fraction * cells - 0.001f);
    return n < 1 ? 1 : n > cells ? cells : n;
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

// A diamond of the given radius in font pixels, from one rect per row. x is the left edge of its middle column.
static void diamond_draw(int x, int y, int s, int radius, vec4s color) {
    for (int r = -radius; r <= radius; ++r) {
        int half = radius - abs(r);
        ui_rect(x - half * s, y + (r + radius) * s, (2 * half + 1) * s, s, color);
    }
}

// A triangle of two rows, one pixel wide and then three. dir 1 points up, -1 down.
static void arrow_draw(int x, int y, int s, int dir, vec4s color) {
    ui_rect(x, y + (dir > 0 ? 0 : s), s, s, color);
    ui_rect(x - s, y + (dir > 0 ? s : 0), 3 * s, s, color);
}

static void compass_draw(int px_w, int s) {
    const int width = (int)lroundf(COMPASS_WIDTH_PERCENT / 100.0f * px_w);
    const int left = (px_w - width) / 2, top = INSET * s, height = COMPASS_BAND_H * s;
    const int centre = left + (width - s) / 2; // left edge of the middle column
    const float heading = compass_heading(camera.yaw);
    ui_rect(left, top, width, height, COMPASS_BAND);

    static const char *const LETTERS[4] = { "N", "E", "S", "W" };
    for (int k = (int)floorf((heading - COMPASS_SPAN) / COMPASS_TICK_STEP); k <= (int)ceilf((heading + COMPASS_SPAN) / COMPASS_TICK_STEP); ++k) {
        float rel = k * COMPASS_TICK_STEP - heading;
        if (fabsf(rel) >= COMPASS_SPAN) continue;
        int x = centre + (int)lroundf(rel / COMPASS_SPAN * width / 2);
        int step = ((k % 24) + 24) % 24; // 15 degree steps around the circle
        if (step % 6 == 0) {
            const char *letter = LETTERS[step / 6];
            int w = (int)ui_text_width(letter, s), lx = x + (s - w) / 2;
            if (lx >= left && lx + w <= left + width) ui_text(lx, top + COMPASS_LETTER_Y * s, s, letter, COMPASS_INK);
        } else {
            ui_rect(x, top, s, (step % 3 == 0 ? COMPASS_TALL_TICK_H : COMPASS_TICK_H) * s, COMPASS_INK);
        }
    }
    ui_rect(centre, top, s, COMPASS_CENTRE_H * s, COMPASS_CENTRE);

    compass_mark marks[1 + BEACON_MAX];
    int n = compass_marks(camera.position, camera.yaw, marks, 1 + BEACON_MAX);
    const int radius = COMPASS_MARK_SIZE / 2, mark_top = top + height + COMPASS_ARROW_ZONE * s;
    for (int i = 0; i < n; ++i) {
        const compass_mark *m = &marks[i];
        int x = centre + (int)lroundf(m->offset * width / 2);
        vec4s body = MARK_MACHINE_BODY, arrow = MARK_MACHINE_TOP;
        if (m->kind == MARK_BEACON) {
            body = arrow = (vec4s){ BEACON_RGB[m->colour][0] / 255.0f, BEACON_RGB[m->colour][1] / 255.0f,
                                    BEACON_RGB[m->colour][2] / 255.0f, 1.0f };
            diamond_draw(x, mark_top, s, radius, MARK_OUTLINE);
            diamond_draw(x, mark_top + s, s, radius - 1, body);
        } else {
            const int inner = COMPASS_MARK_SIZE - 2, top_half = inner / 2;
            ui_rect(x - radius * s, mark_top, COMPASS_MARK_SIZE * s, COMPASS_MARK_SIZE * s, MARK_OUTLINE);
            ui_rect(x - (radius - 1) * s, mark_top + s, inner * s, top_half * s, MARK_MACHINE_TOP);
            ui_rect(x - (radius - 1) * s, mark_top + (1 + top_half) * s, inner * s, (inner - top_half) * s, MARK_MACHINE_BODY);
        }
        if (m->pinned) { // pointing outward, beside the marker
            int dir = m->offset > 0 ? 1 : -1, mid = mark_top + radius * s;
            int ax = x + dir * (radius + COMPASS_ARROW_GAP + 1) * s;
            ui_rect(ax, mid - s, s, 3 * s, arrow);
            ui_rect(ax + dir * s, mid, s, s, arrow);
        }
        if (m->vertical > 0) arrow_draw(x, mark_top - 3 * s, s, 1, arrow);
        else if (m->vertical < 0) arrow_draw(x, mark_top + (COMPASS_MARK_SIZE + 1) * s, s, -1, arrow);
    }
}

// The lantern's flame in its glass, burning down from the top.
static void flame_draw(int x, int y, int s, float fuel) {
    const int rows = filled_cells(fuel, FUEL_STEPS);
    ui_rect(x, y, GLASS_W * s, s, GLASS);
    ui_rect(x, y + (GLASS_H - 1) * s, GLASS_W * s, s, GLASS);
    ui_rect(x, y + s, s, FUEL_STEPS * s, GLASS);
    ui_rect(x + (GLASS_W - 1) * s, y + s, s, FUEL_STEPS * s, GLASS);
    if (!rows) return;
    const int top = y + (1 + FUEL_STEPS - rows) * s;
    ui_rect(x + s, top, (GLASS_W - 2) * s, rows * s, FUEL_COLOR);
    ui_rect(x + s, top, (GLASS_W - 2) * s, s, FLAME_TIP);
}

typedef struct {
    int icon_w; // font pixels, its gap to the count not included
    char count[32];
    vec4s color;
} hud_item;

static void gear_draw(const game_state *g, int px_h, int s) {
    enum { PACK, LAMPS, LADDERS, BEACONS, ITEMS };
    hud_item items[ITEMS] = {
        [PACK]    = { .icon_w = CELL_H, .color = g->carried >= game_capacity(g) ? FULL_COLOR : COUNT_COLOR },
        [LAMPS]   = { .icon_w = ICON_W, .color = COUNT_COLOR },
        [LADDERS] = { .icon_w = LADDER_ICON_SIZE, .color = COUNT_COLOR },
        [BEACONS] = { .icon_w = BEACON_ICON_W, .color = COUNT_COLOR },
    };
    snprintf(items[PACK].count, sizeof items[PACK].count, "%d/%d", g->carried, game_capacity(g));
    snprintf(items[LAMPS].count, sizeof items[LAMPS].count, "%d", g->lamps);
    if (g->ladders > 0) snprintf(items[LADDERS].count, sizeof items[LADDERS].count, "%d", g->ladders);
    if (g->beacons > 0) snprintf(items[BEACONS].count, sizeof items[BEACONS].count, "%d", g->beacons);

    int inner = 2 * PLATE_PAD + (g->has_lantern ? GLASS_W + COUNT_GAP : 0) - COUNT_GAP;
    for (int i = 0; i < ITEMS; ++i)
        if (*items[i].count) inner += items[i].icon_w + ICON_GAP + (int)ui_text_width(items[i].count, 1) - 1 + COUNT_GAP;

    const int left = INSET * s, top = px_h - (PLATE_INSET + PLATE_H) * s, y = top + (PLATE_H - CELL_H) / 2 * s;
    ui_plate(left, top, (inner + 2 * PLATE_END) * s, PLATE_H * s, s, PLATE);
    ui_screw(left + s, y + 2 * s, s, PLATE);
    ui_screw(left + (PLATE_END + inner + 1) * s, y + 2 * s, s, PLATE);
    ui_rect(left + PLATE_END * s, top + s, inner * s, (PLATE_H - 2) * s, PLATE_WINDOW);

    int x = left + (PLATE_END + PLATE_PAD) * s;
    if (g->has_lantern) {
        flame_draw(x, y - s, s, g->fuel / game_fuel_max(g));
        x += (GLASS_W + COUNT_GAP) * s;
    }
    for (int i = 0; i < ITEMS; ++i) {
        const hud_item *it = &items[i];
        if (!*it->count) continue;
        const int size = LADDER_ICON_SIZE;
        switch (i) {
        case PACK: ui_icon(x, y, s, ICON_AGATE); break;
        case LAMPS: ui_sprite(x, y, ICON_W * s, ICON_H * s, icon_uv(LAMP, ICON_TILE_X, ICON_TILE_Y, ICON_W, ICON_H), ICON_TINT); break;
        case LADDERS: ui_sprite(x, y + (CELL_H - size) * s, size * s, size * s,
                                icon_uv(LADDER_PX, LADDER_ICON_TILE_X, LADDER_ICON_TILE_Y, size, size), ICON_TINT); break;
        case BEACONS: ui_sprite(x, y, BEACON_ICON_W * s, ICON_H * s,
                                icon_uv(BEACON, BEACON_ICON_TILE_X, BEACON_ICON_TILE_Y, BEACON_ICON_W, ICON_H), ICON_TINT); break;
        }
        x += (it->icon_w + ICON_GAP) * s;
        ui_text(x, y, s, it->count, it->color);
        x += (int)ui_text_width(it->count, s) + (COUNT_GAP - 1) * s;
    }
}

// The word is the meter: each letter is a quarter, and they go out from the last, from the top down.
static void dark_draw(const game_state *g, int px_w, int px_h, int s) {
    static const char WORD[] = "DARK";
    const int size = DARK_SCALE * s, x = (px_w - (int)ui_text_width(WORD, size)) / 2, y = px_h * DARK_TOP_PERCENT / 100;
    const vec4s edge = { 0, 0, 0, 0.8f };
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) ui_text(x + dx * s, y + dy * s, size, WORD, edge);

    // At the end the whole word pulses, or the meter would get quieter as the danger grows.
    const float pulse = g->dark <= DARK_LAST ? 0.5f + 0.5f * sinf(g->game_time * DARK_PULSE) : 0;
    vec4s out = DARK_COLOR, lit = DARK_COLOR;
    out.w = DARK_OUT_ALPHA + 0.35f * pulse;
    lit.x += (1 - lit.x) * pulse;
    lit.y += (1 - lit.y) * pulse;
    ui_text(x, y, size, WORD, out);
    for (int i = 0; WORD[i]; ++i) {
        const int rows = filled_cells(dark_letter_lit(g->dark, i), CELL_H);
        ui_glyph_rows(x + i * FONT_CELL * size, y, size, WORD[i], CELL_H - rows, rows, lit);
    }
}

extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h) {
    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;

    ui_begin(px_w, px_h);
    gear_draw(g, px_h, s);
    compass_draw(px_w, s);
    crosshair_draw(crosshair, px_w, px_h, s);
    if (g->dark < 1) dark_draw(g, px_w, px_h, s);
    ui_end(0);
}
