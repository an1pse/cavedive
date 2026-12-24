#include "gfx.h"

#define ROW_PAD 2 // font pixels: highlight above and below its glyphs, which are 7 high
#define SETTINGS_ALPHA 0.6f // of the background there: the world shows through, to judge the field of view by

static const vec4s BACKGROUND = { 4 / 255.0f, 17 / 255.0f, 10 / 255.0f, 0.93f };
static const vec4s INK        = { 4 / 255.0f, 17 / 255.0f, 10 / 255.0f, 1.0f };
static const vec4s GREEN      = { 93 / 255.0f, 255 / 255.0f, 154 / 255.0f, 1.0f };
static const vec4s GLOW       = { 93 / 255.0f, 255 / 255.0f, 154 / 255.0f, 0.25f };

static void glowing_text(int x, int y, int s, const char *text) {
    ui_text(x - 1, y, s, text, GLOW);
    ui_text(x + 1, y, s, text, GLOW);
    ui_text(x, y - 1, s, text, GLOW);
    ui_text(x, y + 1, s, text, GLOW);
    ui_text(x, y, s, text, GREEN);
}

extern void screen_draw(const menu_state *m, const game_state *g, int px_w, int px_h) {
    char lines[MENU_MAX_LINES][MENU_COLS];
    int highlight = -1;
    int n = menu_lines(m, g, lines, MENU_MAX_LINES, &highlight);
    const menu_layout l = menu_layout_for(m, g, px_w, px_h);
    const int s = l.scale, x = l.x;
    vec4s background = BACKGROUND;
    if (m->open == MENU_SETTINGS) background.w = SETTINGS_ALPHA;

    ui_begin(px_w, px_h);
    ui_rect(0, 0, px_w, px_h, background);

    for (int i = 0; i < n; ++i) {
        const int y = menu_line_top(&l, i);
        if (i == highlight) {
            ui_rect(x - ROW_PAD * s, y - ROW_PAD * s, ((MENU_COLS - 1) * FONT_CELL + 2 * ROW_PAD) * s,
                    (7 + 2 * ROW_PAD) * s, GREEN);
            ui_text(x, y, s, lines[i], INK);
        } else {
            glowing_text(x, y, i == 0 ? s * l.title_scale : s, lines[i]);
        }
    }

    ui_end(1);
}
