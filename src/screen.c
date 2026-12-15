#include "gfx.h"

// Sizes are in font pixels; the scale turns them into whole screen pixels.
#define SCREEN_FONT_PIXELS 240 // screen height in font pixels, above the minimum scale
#define MIN_SCALE 2            // unless the lines don't fit
#define FONT_CELL 8
#define LINE_H 13
#define ROW_PAD 2 // highlight above and below its glyphs, which are 7 high
#define MARGIN 8
#define OWNED_TITLE_SCALE 2 // the title once the machine is yours, times the text's scale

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
    int title_scale = m->open == MENU_MACHINE && g->machine_owned ? OWNED_TITLE_SCALE : 1;

    const int width = (MENU_COLS - 1) * FONT_CELL + 2 * MARGIN;
    const int text_height = (n - 1 + title_scale) * LINE_H;
    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;
    while (s > 1 && (width * s > px_w || (text_height + 2 * MARGIN) * s > px_h)) --s;

    ui_begin(px_w, px_h);
    ui_rect(0, 0, px_w, px_h, BACKGROUND);

    int x = MARGIN * s, y = (px_h - text_height * s) / 2;
    for (int i = 0; i < n; ++i) {
        if (i == highlight) {
            ui_rect(x - ROW_PAD * s, y - ROW_PAD * s, ((MENU_COLS - 1) * FONT_CELL + 2 * ROW_PAD) * s,
                    (7 + 2 * ROW_PAD) * s, GREEN);
            ui_text(x, y, s, lines[i], INK);
        } else {
            glowing_text(x, y, i == 0 ? s * title_scale : s, lines[i]);
        }
        y += LINE_H * (i == 0 ? title_scale : 1) * s;
    }

    ui_end(1);
}
