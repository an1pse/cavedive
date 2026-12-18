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
#define COUNT_GAP 3 // between the fuel bar, the carried count, the lamps, the ladders and the beacons
#define ICON_W 4 // the lamp icon, as tall as a glyph
#define ICON_H CELL_H
#define ICON_GAP 1 // between an icon and its count
#define LADDER_ICON_SIZE 6 // square, on the same baseline
#define DARK_GAP 3 // between DARK and its cells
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

#define FUEL_CELLS 6
#define DARK_CELLS 5
#define DARK_TOP_PERCENT 22 // of the screen height
#define EMPTY_ALPHA 0.2f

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

// What is in hand, at the lower right. A sprite pixel is a whole number of screen pixels.
#define HELD_MIN_SCALE 4
#define HELD_SCREEN_PIXELS 90 // screen height in sprite pixels, above the minimum scale: the sprite fills about a third
#define HELD_RIGHT_GAP 0.04f // of the screen width

static const vec4s FUEL_COLOR      = { 255 / 255.0f, 180 / 255.0f, 90 / 255.0f, 1.0f };
static const vec4s COUNT_COLOR     = { 242 / 255.0f, 234 / 255.0f, 216 / 255.0f, 1.0f };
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

extern void held_draw(held_pose p, vec3s tint, int px_w, int px_h) {
    int s = px_h / HELD_SCREEN_PIXELS;
    if (s < HELD_MIN_SCALE) s = HELD_MIN_SCALE;
    const float size = HELD_SPRITE_SIZE * s;
    vec4s color = { fminf(tint.x, 1.0f), fminf(tint.y, 1.0f), fminf(tint.z, 1.0f), 1.0f };

    ui_begin(px_w, px_h);
    ui_sprite(px_w * (1 - HELD_RIGHT_GAP) - size + p.dx * s, px_h - size + p.dy * s, size, size,
              atlas_held_uv(p.sprite), color);
    ui_end(0);
}

extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h) {
    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;

    ui_begin(px_w, px_h);

    int x = INSET * s, y = px_h - (INSET + CELL_H) * s;
    if (g->has_lantern) {
        cells_draw(x, y, s, FUEL_CELLS, g->fuel / game_fuel_max(g), FUEL_COLOR);
        x += (FUEL_CELLS * CELL_STEP + COUNT_GAP) * s;
    }
    char count[32];
    snprintf(count, sizeof count, "%d/%d", g->carried, game_capacity(g));
    ui_text(x, y, s, count, COUNT_COLOR);
    x += (int)ui_text_width(count, s) + COUNT_GAP * s;
    ui_sprite(x, y, ICON_W * s, ICON_H * s, icon_uv(LAMP, ICON_TILE_X, ICON_TILE_Y, ICON_W, ICON_H), ICON_TINT);
    x += (ICON_W + ICON_GAP) * s;
    snprintf(count, sizeof count, "%d", g->lamps);
    ui_text(x, y, s, count, COUNT_COLOR);
    if (g->ladders > 0) {
        const int size = LADDER_ICON_SIZE;
        x += (int)ui_text_width(count, s) + COUNT_GAP * s;
        ui_sprite(x, y + (CELL_H - size) * s, size * s, size * s,
                  icon_uv(LADDER_PX, LADDER_ICON_TILE_X, LADDER_ICON_TILE_Y, size, size), ICON_TINT);
        x += (size + ICON_GAP) * s;
        snprintf(count, sizeof count, "%d", g->ladders);
        ui_text(x, y, s, count, COUNT_COLOR);
    }
    if (g->beacons > 0) {
        x += (int)ui_text_width(count, s) + COUNT_GAP * s;
        ui_sprite(x, y, BEACON_ICON_W * s, ICON_H * s,
                  icon_uv(BEACON, BEACON_ICON_TILE_X, BEACON_ICON_TILE_Y, BEACON_ICON_W, ICON_H), ICON_TINT);
        x += (BEACON_ICON_W + ICON_GAP) * s;
        snprintf(count, sizeof count, "%d", g->beacons);
        ui_text(x, y, s, count, COUNT_COLOR);
    }

    compass_draw(px_w, s);
    crosshair_draw(crosshair, px_w, px_h, s);

    if (g->dark < 1) {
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
