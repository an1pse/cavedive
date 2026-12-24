#include <math.h>
#include "gfx.h"

// Sizes are in font pixels. Where the lines and keys are is worked out in menu_layout_for.
#define TEXT_W ((MENU_COLS - 1) * FONT_CELL)
#define ROW_PAD 2 // beside a highlighted line's text

// The machine's face, from the top of the layout's frame.
#define LIP 8          // the hood around the glass
#define HOOD_TOP 30
#define EYE_W 72
#define EYE_H 28
#define EYE_RIM 4
#define EYE_FROM_MIDDLE 14 // half the gap between the two
#define PUPIL_W 22
#define PUPIL_H 9      // at an openness of 1
#define PUPIL_TRAVEL 4 // up or down from the middle, following the selected row
#define UNIT_STEP 6    // between the units in the pack

// The keys of the other menus.
#define KEY_EDGE 3 // the front of a key that is up
#define KEY_EDGE_DOWN 1
#define KNOB_W 6

#define RGB(r, g, b) { (r) / 255.0f, (g) / 255.0f, (b) / 255.0f, 1.0f }
static const vec4s BEIGE   = RGB(196, 183, 150);
static const vec4s STRIPE  = RGB(196, 69, 44);
static const vec4s WELL    = RGB(38, 35, 32); // what keys and screens sit in
static const vec4s KEY     = RGB(236, 226, 198);
static const vec4s KEY_INK = RGB(46, 44, 42);
static const vec4s RED_KEY = RGB(186, 62, 40);
static const vec4s RED_KEY_DIM = RGB(116, 34, 22); // every other moment, while it asks
static const vec4s OUTLINE = RGB(255, 255, 255);
static const vec4s LEVEL   = RGB(255, 244, 214); // the mark at the edge of the warm light
static const vec4s SHADE   = { 0, 0, 0, 0.72f };  // over the world, behind the machine's face
static const vec4s SHADE_PAUSE = { 0, 0, 0, 0.35f };
static const vec4s SHADE_SETTINGS = { 0, 0, 0, 0.1f }; // the field of view is judged by what shows

// What glows on the machine's glass: green while it is the machine's, warm as far as the stake reaches.
typedef struct { vec4s light, glow, dim, glass; } phosphor;
#define PHOSPHOR(r, g, b, gr, gg, gb) { RGB(r, g, b), { (r) / 255.0f, (g) / 255.0f, (b) / 255.0f, 0.25f }, \
                                        { (r) / 255.0f, (g) / 255.0f, (b) / 255.0f, 0.18f }, RGB(gr, gg, gb) }
static const phosphor GREEN = PHOSPHOR(93, 255, 154, 4, 17, 10);
static const phosphor WARM  = PHOSPHOR(255, 180, 90, 30, 15, 4);

static void glowing_text(int x, int y, int s, const char *text, const phosphor *p) {
    ui_text(x - 1, y, s, text, p->glow);
    ui_text(x + 1, y, s, text, p->glow);
    ui_text(x, y - 1, s, text, p->glow);
    ui_text(x, y + 1, s, text, p->glow);
    ui_text(x, y, s, text, p->light);
}

static menu_box eye_box(menu_box frame, int s, int side) {
    const int middle = frame.x + frame.w / 2;
    return (menu_box){ side ? middle + EYE_FROM_MIDDLE * s : middle - (EYE_FROM_MIDDLE + EYE_W) * s, frame.y, EYE_W * s, EYE_H * s };
}

static void eye_casings(menu_box frame, int s) {
    for (int side = 0; side < 2; ++side) {
        menu_box b = eye_box(frame, s, side);
        ui_plate(b.x, b.y, b.w, b.h, s, BEIGE);
        ui_rect(b.x + b.w / 4, b.y + b.h, b.w / 2, (HOOD_TOP - EYE_H) * s, WELL); // its foot
    }
}

static void eyes_draw(const menu_state *m, const game_state *g, int items, menu_box frame, int s) {
    const phosphor *p = g->machine_owned ? &WARM : &GREEN; // the last part of it to change hands
    const float open = menu_eyes(m), at = items > 1 ? m->gaze / (items - 1) * 2 - 1 : 0;
    int h = (int)lroundf(PUPIL_H * open) * s;
    if (h < s) h = s; // a line, when all but shut
    for (int side = 0; side < 2; ++side) {
        menu_box b = eye_box(frame, s, side);
        ui_rect(b.x + EYE_RIM * s, b.y + EYE_RIM * s, b.w - 2 * EYE_RIM * s, b.h - 2 * EYE_RIM * s, p->glass);
        const int x = b.x + (b.w - PUPIL_W * s) / 2, room = (b.h - h) / 2 - (EYE_RIM + 1) * s; // the glow stays inside the rim
        int travel = (int)lroundf(at * PUPIL_TRAVEL * s);
        travel = travel < -room ? -room : travel > room ? room : travel;
        const int y = b.y + (b.h - h) / 2 + travel;
        ui_rect(x - s, y - s, (PUPIL_W + 2) * s, h + 2 * s, p->glow);
        ui_rect(x, y, PUPIL_W * s, h, p->light);
    }
}

static void hood_draw(menu_box frame, int s) {
    const int x = frame.x - LIP * s, y = frame.y + HOOD_TOP * s, w = frame.w + 2 * LIP * s, h = frame.h - HOOD_TOP * s;
    ui_plate(x, y, w, h, s, BEIGE);
    const vec4s seam = { 0, 0, 0, 0.28f }, scuff = { 0, 0, 0, 0.14f };
    for (int i = 1; i < 4; ++i) {
        ui_rect(x + w * i / 4, y + s, s, (LIP - 2) * s, seam);
        ui_rect(x + w * i / 4, y + h - (LIP - 1) * s, s, (LIP - 2) * s, seam);
    }
    for (int i = 0; i < 26; ++i) // worn paint, more of it low down
        ui_rect(x + (LIP + i * 89 % (frame.w / s)) * s, i % 3 ? y + h - (2 + i % 5) * s : y + (2 + i % 4) * s, (1 + i % 3) * s, s, scuff);
    for (int i = 0; i < 4; ++i) // the machine's dashes, along its foot
        ui_rect(x + w * (2 * i + 1) / 8 - 12 * s, y + h - 5 * s, 24 * s, 2 * s, STRIPE);
    // Inside the frame, so that a narrow window shows them too.
    ui_screw(frame.x + 2 * s, y + 3 * s, s, BEIGE);
    ui_screw(frame.x + frame.w - 5 * s, y + 3 * s, s, BEIGE);
    ui_screw(frame.x + 2 * s, y + h - 6 * s, s, BEIGE);
    ui_screw(frame.x + frame.w - 5 * s, y + h - 6 * s, s, BEIGE);
    ui_rect(frame.x - s, y + (LIP - 1) * s, frame.w + 2 * s, h - (2 * LIP - 2) * s, WELL);
}

// The icon of an item of the machine's, or -1. A tool shows the tier on sale.
static int item_icon(int item, const game_state *g) {
    static const int ICON[] = { -1, ICON_DRILL, ICON_LANTERN, ICON_PACK, ICON_LAMP, ICON_LADDER, ICON_BEACON, ICON_BLADE, ICON_STAKE, -1 };
    return item == 1 ? ICON_DRILL + g->tool_tier + (econ_next_cost(ECON_TOOL, g) >= 0) : ICON[item];
}

static void glass_draw(const menu_state *m, const game_state *g, const menu_layout *l, char lines[][MENU_COLS], int highlight, const phosphor *p) {
    const int s = l->scale, top = l->frame.y + (HOOD_TOP + LIP) * s;
    ui_rect(l->frame.x, top, l->frame.w, l->frame.y + l->frame.h - LIP * s - top, p->glass);
    for (int i = 0; i < l->lines; ++i) {
        const menu_box b = l->line[i];
        const int y = b.y + l->text_dy, item = i - l->first;
        if (lines[i][0] == '-') { // a rule
            ui_rect(l->text_x, b.y + s, TEXT_W * s, s, p->dim);
            continue;
        }
        if (i == highlight) {
            ui_rect(l->text_x - ROW_PAD * s, b.y + s / 2, (TEXT_W + 2 * ROW_PAD) * s, b.h - s, p->light);
            ui_text(l->text_x, y, s, lines[i], p->glass);
        } else {
            glowing_text(l->text_x, y, s, lines[i], p);
        }
        const int icon = item >= 0 && i < l->lines - 2 ? item_icon(item, g) : -1;
        if (icon >= 0) ui_icon(b.x - 2 * s, b.y + 2 * s, s, (ui_icon_name)icon);
    }
    const int full = menu_pack_shown(m, g), room = game_capacity(g);
    for (int i = 0; i < room; ++i) {
        const int x = l->text_x + i * UNIT_STEP * s, y = l->pack.y + s;
        if (i < full) ui_icon(x, y, s, ICON_UNIT);
        else ui_rect(x + s, y + 2 * s, 3 * s, 2 * s, p->dim);
    }
}

static void machine_draw_face(const menu_state *m, const game_state *g, const menu_layout *l, char lines[][MENU_COLS], int highlight,
                              int px_w, int px_h) {
    const int s = l->scale;
    ui_begin(px_w, px_h);
    ui_rect(0, 0, px_w, px_h, SHADE);
    eye_casings(l->frame, s);
    hood_draw(l->frame, s);
    ui_end(0);

    ui_begin(px_w, px_h);
    eyes_draw(m, g, l->lines - 2 - l->first, l->frame, s);
    glass_draw(m, g, l, lines, highlight, &GREEN);
    ui_end(1);

    // The player's share, from the bottom up: the same glass again in warm light, as far as the stake reaches. It is measured
    // on the text, so that the first percent already colours some.
    if (g->stake <= 0) return;
    const int title = l->line[0].y + l->text_dy, foot = l->line[l->lines - 1].y + l->text_dy + (FONT_CELL - 1) * s;
    const int edge = g->stake >= 100 ? l->frame.y + (HOOD_TOP + LIP) * s : foot - (foot - title) * g->stake / 100;
    ui_begin(px_w, px_h);
    glass_draw(m, g, l, lines, highlight, &WARM);
    if (g->stake < 100) { // in the margins, clear of the text
        ui_rect(l->frame.x, edge, 4 * s, s, LEVEL);
        ui_rect(l->frame.x + l->frame.w - 4 * s, edge, 4 * s, s, LEVEL);
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, px_w, px_h - edge);
    ui_end(1);
    glDisable(GL_SCISSOR_TEST);
}

static void key_draw(menu_box b, int s, bool down, vec4s paint) {
    const int edge = (down ? KEY_EDGE_DOWN : KEY_EDGE) * s, sunk = (KEY_EDGE * s - edge);
    const vec4s front = { paint.x * 0.55f, paint.y * 0.55f, paint.z * 0.55f, 1 };
    if (down) ui_rect(b.x - s, b.y + sunk - s, b.w + 2 * s, b.h - sunk + 2 * s, OUTLINE);
    ui_rect(b.x, b.y + sunk, b.w, b.h - sunk, front);
    ui_plate(b.x, b.y + sunk, b.w, b.h - sunk - edge, s, paint);
}

static void slot_draw(menu_box slot, int s, float at) {
    const int x = slot.x + (int)lroundf(at * (slot.w - KNOB_W * s));
    ui_rect(slot.x, slot.y + 2 * s, slot.w, slot.h - 4 * s, WELL);
    ui_rect(slot.x + s, slot.y + 3 * s, x - slot.x, slot.h - 6 * s, WARM.light);
    ui_rect(x, slot.y, KNOB_W * s, slot.h, KEY_INK);
    ui_plate(x + s, slot.y + s, (KNOB_W - 2) * s, slot.h - 2 * s, s, STRIPE);
}

static void keys_draw(const menu_state *m, const menu_layout *l, char lines[][MENU_COLS], int highlight, int px_w, int px_h) {
    const int s = l->scale, last = l->lines - 1;
    const menu_box f = l->frame, first = l->line[l->first];
    const bool pause = m->open == MENU_PAUSE;
    ui_begin(px_w, px_h);
    ui_rect(0, 0, px_w, px_h, pause ? SHADE_PAUSE : SHADE_SETTINGS);
    ui_plate(f.x, f.y, f.w, f.h, s, BEIGE);
    for (int i = 0; i < 4; ++i) ui_screw(i % 2 ? f.x + f.w - 5 * s : f.x + 2 * s, i / 2 ? f.y + f.h - 5 * s : f.y + 2 * s, s, BEIGE);
    ui_text(l->text_x, l->line[0].y + l->text_dy, s, lines[0], KEY_INK);
    ui_rect(first.x - 2 * s, first.y - 2 * s, first.w + 4 * s, l->line[last].y + l->line[last].h - first.y + 4 * s, WELL);

    for (int i = l->first; i < l->lines; ++i) {
        const bool down = i == highlight, red = pause && i == last; // NEW GAME, which deletes the save
        const bool dim = red && m->confirming && fmodf(m->time, 0.6f) >= 0.3f;
        const int sunk = down ? (KEY_EDGE - KEY_EDGE_DOWN) * s : 0;
        key_draw(l->line[i], s, down, dim ? RED_KEY_DIM : red ? RED_KEY : KEY);
        ui_text(l->text_x, l->line[i].y + l->text_dy + sunk, s, lines[i], red ? KEY : KEY_INK);
        if (pause || l->line[i].h <= l->line[last].h) continue; // only sliders have taller keys, and there are two
        menu_box slot = menu_slot(l, i);
        slot.y += sunk;
        slot_draw(slot, s, i == l->first ? settings.volume / 100.0f : (float)(settings.fov - FOV_MIN) / (FOV_MAX - FOV_MIN));
    }
    ui_end(0);
}

extern void screen_draw(const menu_state *m, const game_state *g, int px_w, int px_h) {
    char lines[MENU_MAX_LINES][MENU_COLS];
    int highlight = -1;
    menu_lines(m, g, lines, MENU_MAX_LINES, &highlight);
    const menu_layout l = menu_layout_for(m, g, px_w, px_h);
    if (m->open == MENU_MACHINE) machine_draw_face(m, g, &l, lines, highlight, px_w, px_h);
    else keys_draw(m, &l, lines, highlight, px_w, px_h);
}

extern void screen_shut_draw(const menu_state *m, const game_state *g, int px_w, int px_h) {
    menu_state was = *m;
    was.open = MENU_MACHINE;
    const menu_layout l = menu_layout_for(&was, g, px_w, px_h);
    ui_begin(px_w, px_h);
    eye_casings(l.frame, l.scale);
    ui_end(0);
    ui_begin(px_w, px_h);
    eyes_draw(m, g, l.lines - 2 - l.first, l.frame, l.scale);
    ui_end(1);
}
