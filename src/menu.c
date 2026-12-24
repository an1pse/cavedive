#include <stdio.h>
#include <string.h>
#include "vixx.h"
#include "sound.h"

#define MINERAL_NAME "RED" // placeholder; in capitals, like every line
#define SPARED_LINE "THE MACHINE SPARES YOU A LAMP"

enum { SELL, TOOL, LANTERN, PACK, BUY_LAMP, BUY_LADDER, BUY_BEACON, BUY_BLADE, STAKE, CLOSE, MACHINE_ITEMS };
enum { RESUME, SETTINGS, SAVE_QUIT, NEW_GAME, PAUSE_ITEMS };
enum { VOLUME, CROUCH, FOV, BACK, SETTINGS_ITEMS };

// Sizes are in font pixels; the scale turns them into whole screen pixels.
#define SCREEN_FONT_PIXELS 240 // screen height in font pixels, above the minimum scale
#define MIN_SCALE 2            // unless the lines don't fit
#define GLYPH_H 7
#define LINE_H 13
#define MARGIN 8
#define OWNED_TITLE_SCALE 2 // the title once the machine is yours, times the text's scale
#define REST_RADIUS 4 // a pointer this near its last click hasn't moved on
#define TEXT_W ((MENU_COLS - 1) * FONT_CELL)

#define BAR_COL 16   // where a slider's cells start in its line, after the bracket
#define BAR_CELLS 20

static const char *const TOOL_NAME[] = { "DRILL", "BETTER DRILL", "BEST DRILL" };
_Static_assert(sizeof TOOL_NAME / sizeof *TOOL_NAME == TOOL_TIERS, "one name per tool tier");

static const char RULE[] = "-----------------------------------------------";
static const char DOTS[] = "...............................................";
_Static_assert(sizeof RULE == MENU_COLS && sizeof DOTS == MENU_COLS, "both span a whole line");

menu_state menu;

static int item_count(menu_kind k) {
    return k == MENU_MACHINE ? MACHINE_ITEMS : k == MENU_PAUSE ? PAUSE_ITEMS : k == MENU_SETTINGS ? SETTINGS_ITEMS : 0;
}

extern void menu_open(menu_state *m, menu_kind k, game_state *g) {
    *m = (menu_state){ .open = k };
    sound_menu(MENU_SOUND_KEY);
    if (k == MENU_MACHINE) {
        g->fuel = game_fuel_max(g);
        m->spared = game_lifeline(g);
    }
}

static menu_action machine_activate(int item, game_state *g) {
    switch (item) {
    case SELL:     econ_sell(g); break;
    case TOOL:     econ_buy_tool(g); break;
    case LANTERN:  econ_buy_lantern(g); break;
    case PACK:     econ_buy_pack(g); break;
    case BUY_LAMP: econ_buy_lamp(g); break;
    case BUY_LADDER: econ_buy_ladder(g); break;
    case BUY_BEACON: econ_buy_beacon(g); break;
    case BUY_BLADE: econ_buy_blade(g); break;
    case STAKE:    econ_buy_stake(g); break;
    case CLOSE:    return ACT_CLOSE;
    }
    return ACT_NONE;
}

static menu_action pause_activate(menu_state *m) {
    switch (m->selected) {
    case RESUME:    return ACT_CLOSE;
    case SETTINGS:
        *m = (menu_state){ .open = MENU_SETTINGS };
        return ACT_NONE;
    case SAVE_QUIT: return ACT_SAVE_QUIT;
    case NEW_GAME:
        m->confirming = !m->confirming;
        return m->confirming ? ACT_NONE : ACT_NEW_GAME;
    }
    return ACT_NONE;
}

static menu_action settings_leave(menu_state *m) {
    *m = (menu_state){ .open = MENU_PAUSE, .selected = SETTINGS };
    return ACT_SAVE_SETTINGS;
}

// The slider of a settings item, or NULL.
static int *slider(int item, int *min, int *max) {
    *min = item == FOV ? FOV_MIN : 0;
    *max = item == FOV ? FOV_MAX : 100;
    return item == VOLUME ? &settings.volume : item == FOV ? &settings.fov : NULL;
}

static bool on_slider(const menu_state *m) {
    int min, max;
    return m->open == MENU_SETTINGS && slider(m->selected, &min, &max);
}

static void slider_set(int item, int value) {
    int min, max, *at = slider(item, &min, &max);
    value = value < min ? min : value > max ? max : value;
    if (value == *at) return;
    *at = value;
    sound_menu(MENU_SOUND_KEY); // at the new volume
}

// A or D on the settings page.
static void adjust(const menu_state *m, int by) {
    int min, max, *at = slider(m->selected, &min, &max);
    if (at) slider_set(m->selected, *at + by * SETTING_STEP);
    else if (m->selected == CROUCH) {
        settings.toggle_crouch = !settings.toggle_crouch;
        sound_menu(MENU_SOUND_KEY);
    }
}

static menu_action activate(menu_state *m, game_state *g) {
    int credits = g->credits; // a sale raises them, a purchase lowers them, and what can't be afforded leaves them be
    menu_action act = ACT_NONE;
    if (m->open == MENU_MACHINE) act = machine_activate(m->selected, g);
    else if (m->open == MENU_PAUSE) act = pause_activate(m);
    else if (m->selected == BACK) act = settings_leave(m);
    else if (m->selected == CROUCH) settings.toggle_crouch = !settings.toggle_crouch;
    sound_menu(g->credits > credits ? MENU_SOUND_SELL : g->credits < credits ? MENU_SOUND_BUY : MENU_SOUND_KEY);
    return act;
}

static void move_selection(menu_state *m, int by) {
    int n = item_count(m->open);
    m->selected = (m->selected + by + n) % n;
    m->confirming = false;
}

extern menu_action menu_key(menu_state *m, game_state *g, SDL_Scancode key) {
    if (m->open == MENU_NONE) return ACT_NONE;
    m->dragging = false;
    switch (key) {
    case SDL_SCANCODE_W: case SDL_SCANCODE_UP:   move_selection(m, -1); sound_menu(MENU_SOUND_KEY); break;
    case SDL_SCANCODE_S: case SDL_SCANCODE_DOWN: move_selection(m, 1); sound_menu(MENU_SOUND_KEY); break;
    case SDL_SCANCODE_A: case SDL_SCANCODE_LEFT:  if (m->open == MENU_SETTINGS) adjust(m, -1); break;
    case SDL_SCANCODE_D: case SDL_SCANCODE_RIGHT: if (m->open == MENU_SETTINGS) adjust(m, 1); break;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_SPACE: return activate(m, g);
    case SDL_SCANCODE_E:
        if (m->open != MENU_MACHINE) return ACT_NONE;
        sound_menu(MENU_SOUND_KEY);
        return ACT_CLOSE;
    case SDL_SCANCODE_ESCAPE:
        sound_menu(MENU_SOUND_KEY);
        if (m->open == MENU_SETTINGS) return settings_leave(m);
        if (!m->confirming) return ACT_CLOSE;
        m->confirming = false;
        break;
    default: break;
    }
    return ACT_NONE;
}

// "LABEL ..... 40CR", filling the line; a negative cost reads MAXED.
static void priced_line(char out[MENU_COLS], const char *label, int cost) {
    char price[16] = "MAXED";
    if (cost >= 0) snprintf(price, sizeof price, "%dCR", cost);
    int dots = MENU_COLS - 1 - 2 - (int)strlen(label) - (int)strlen(price);
    if (dots < 0) dots = 0;
    snprintf(out, MENU_COLS, "%s %.*s %s", label, dots, DOTS, price);
}

// In credits, for %g, which writes 5, 5.2 or 25.
static double shown_rate(const game_state *g) { return econ_rate_hundredths(g->stake) / 100.0; }

// The line of a tool or pack names the tier on sale, or the one owned once it is maxed.
static void machine_item_line(char out[MENU_COLS], int item, const game_state *g) {
    char label[MENU_COLS];
    int cost;
    switch (item) {
    case SELL:
        snprintf(out, MENU_COLS, "SELL %d " MINERAL_NAME " @ %gCR = %dCR",
                g->carried, shown_rate(g), econ_sale_total(g));
        break;
    case TOOL:
        cost = econ_next_cost(ECON_TOOL, g);
        priced_line(out, TOOL_NAME[g->tool_tier + (cost >= 0)], cost);
        break;
    case LANTERN:
        if (g->has_lantern) snprintf(out, MENU_COLS, "LANTERN: OWNED");
        else priced_line(out, "LANTERN", econ_next_cost(ECON_LANTERN, g));
        break;
    case PACK: {
        cost = econ_next_cost(ECON_PACK, g);
        game_state shown = { .pack_tier = g->pack_tier + (cost >= 0) };
        snprintf(label, sizeof label, "PACK: CARRY %d", game_capacity(&shown));
        priced_line(out, label, cost);
        break;
    }
    case BUY_LAMP:
        snprintf(label, sizeof label, "PLACEABLE LAMP (HAVE %d)", g->lamps);
        priced_line(out, label, econ_next_cost(ECON_LAMP, g));
        break;
    case BUY_LADDER:
        snprintf(label, sizeof label, "LADDER (HAVE %d)", g->ladders);
        priced_line(out, label, econ_next_cost(ECON_LADDER, g));
        break;
    case BUY_BEACON:
        snprintf(label, sizeof label, "BEACON (HAVE %d)", g->beacons);
        priced_line(out, label, econ_next_cost(ECON_BEACON, g));
        break;
    case BUY_BLADE:
        if (g->has_blade) snprintf(out, MENU_COLS, "SEVERANCE BLADE: OWNED");
        else priced_line(out, "SEVERANCE BLADE", econ_next_cost(ECON_BLADE, g));
        break;
    case STAKE:
        cost = econ_next_cost(ECON_STAKE, g);
        priced_line(out, cost >= 0 ? "STAKE: BUY 1% OF THIS MACHINE" : "STAKE: 100% OWNED", cost);
        break;
    case CLOSE:
        snprintf(out, MENU_COLS, "CLOSE");
        break;
    }
}

static void pause_item_line(char out[MENU_COLS], int item, bool confirming) {
    const char *text = item == RESUME ? "RESUME"
                     : item == SETTINGS ? "SETTINGS"
                     : item == SAVE_QUIT ? "SAVE AND QUIT"
                     : confirming ? "NEW GAME? SELECT AGAIN TO CONFIRM" : "NEW GAME";
    snprintf(out, MENU_COLS, "%s", text);
}

static void settings_item_line(char out[MENU_COLS], int item) {
    static const char FULL[] = "####################", EMPTY[] = "--------------------";
    _Static_assert(sizeof FULL == BAR_CELLS + 1 && sizeof EMPTY == BAR_CELLS + 1, "both span the bar");
    int min, max, *value = slider(item, &min, &max);
    if (value) {
        int full = (*value - min) * BAR_CELLS / (max - min);
        snprintf(out, MENU_COLS, "%-*s[%.*s%s] %d%s", BAR_COL - 1, item == VOLUME ? "SOUND VOLUME" : "FIELD OF VIEW",
                full, FULL, EMPTY + full, *value, item == VOLUME ? "%" : "");
    } else if (item == CROUCH) {
        snprintf(out, MENU_COLS, "%-*s%s", BAR_COL - 1, "CROUCH", settings.toggle_crouch ? "TOGGLE" : "HOLD");
    } else {
        snprintf(out, MENU_COLS, "BACK");
    }
}

extern int menu_lines(const menu_state *m, const game_state *g, char lines[][MENU_COLS], int max, int *highlight) {
    char all[MENU_MAX_LINES][MENU_COLS];
    int n = 0, items = item_count(m->open);
    bool machine = m->open == MENU_MACHINE;
    if (!items) return 0;

    if (!machine) snprintf(all[n++], MENU_COLS, m->open == MENU_PAUSE ? "PAUSED" : "SETTINGS");
    else if (g->machine_owned) snprintf(all[n++], MENU_COLS, "THIS MACHINE IS YOURS");
    else snprintf(all[n++], MENU_COLS, "ASSAY & EXCHANGE  STAKE %d%%", g->stake);
    if (machine && g->has_blade) snprintf(all[n++], MENU_COLS, "SPECTERS LEFT %d", g->specters_left);
    if (machine && m->spared) snprintf(all[n++], MENU_COLS, "%s", SPARED_LINE);
    snprintf(all[n++], MENU_COLS, "%s", RULE);

    *highlight = n + m->selected;
    for (int i = 0; i < items; ++i) {
        if (machine) machine_item_line(all[n++], i, g);
        else if (m->open == MENU_PAUSE) pause_item_line(all[n++], i, m->confirming);
        else settings_item_line(all[n++], i);
    }

    if (machine) {
        snprintf(all[n++], MENU_COLS, "%s", RULE);
        snprintf(all[n++], MENU_COLS, "CREDITS %d   RATE %gCR", g->credits, shown_rate(g));
        snprintf(all[n++], MENU_COLS, "UNSPENT CREDITS ARE AT RISK IN THE DARK");
    }

    if (n > max) n = max;
    memcpy(lines, all, (size_t)n * MENU_COLS);
    return n;
}

extern menu_layout menu_layout_for(const menu_state *m, const game_state *g, int px_w, int px_h) {
    char lines[MENU_MAX_LINES][MENU_COLS];
    int highlight, n = menu_lines(m, g, lines, MENU_MAX_LINES, &highlight);
    int title_scale = m->open == MENU_MACHINE && g->machine_owned ? OWNED_TITLE_SCALE : 1;
    const int text_height = (n - 1 + title_scale) * LINE_H;
    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;
    while (s > 1 && ((TEXT_W + 2 * MARGIN) * s > px_w || (text_height + 2 * MARGIN) * s > px_h)) --s;
    return (menu_layout){ .scale = s, .title_scale = title_scale, .x = MARGIN * s, .y = (px_h - text_height * s) / 2 };
}

extern int menu_line_top(const menu_layout *l, int line) {
    return l->y + (line > 0 ? line - 1 + l->title_scale : 0) * LINE_H * l->scale;
}

// The line of the first item.
static int first_line(const menu_state *m, const game_state *g) {
    char lines[MENU_MAX_LINES][MENU_COLS];
    int highlight = 0;
    menu_lines(m, g, lines, MENU_MAX_LINES, &highlight);
    return highlight - m->selected;
}

extern vec2s menu_spot(const menu_state *m, const game_state *g, int px_w, int px_h) {
    menu_layout l = menu_layout_for(m, g, px_w, px_h);
    return (vec2s){ l.x + TEXT_W * l.scale / 2.0f, menu_line_top(&l, first_line(m, g) + m->selected) + GLYPH_H * l.scale / 2.0f };
}

// The item whose row is at a pixel, or -1. The rows leave no gaps.
static int item_at(const menu_state *m, const game_state *g, vec2s at, int px_w, int px_h) {
    menu_layout l = menu_layout_for(m, g, px_w, px_h);
    float top = menu_line_top(&l, first_line(m, g)) - (LINE_H - GLYPH_H) / 2 * l.scale;
    if (at.x < 0 || at.x >= (TEXT_W + 2 * MARGIN) * l.scale || at.y < top) return -1;
    int item = (int)((at.y - top) / (LINE_H * l.scale));
    return item < item_count(m->open) ? item : -1;
}

// How far along the selected slider's bar a pixel is: 0 to 1 on its cells, and beyond them less or more.
static float along_bar(const menu_state *m, const game_state *g, float x, int px_w, int px_h) {
    menu_layout l = menu_layout_for(m, g, px_w, px_h);
    return (x - l.x - BAR_COL * FONT_CELL * l.scale) / (BAR_CELLS * FONT_CELL * l.scale);
}

static void slide(const menu_state *m, float along) {
    int min, max;
    slider(m->selected, &min, &max);
    along = along < 0 ? 0 : along > 1 ? 1 : along;
    slider_set(m->selected, min + (int)(along * (max - min) / SETTING_STEP + 0.5f) * SETTING_STEP);
}

extern void menu_point(menu_state *m, const game_state *g, vec2s at, bool held, int px_w, int px_h) {
    if (m->open == MENU_NONE) return;
    m->dragging = m->dragging && held;
    if (m->dragging) {
        slide(m, along_bar(m, g, at.x, px_w, px_h));
        return;
    }
    // A purchase can move the rows under a pointer at rest, and the next click must not buy from the one that is then there.
    if (m->open == MENU_MACHINE && m->clicked) {
        if (glms_vec2_distance(at, m->clicked_at) < REST_RADIUS * menu_layout_for(m, g, px_w, px_h).scale) return;
        m->clicked = 0;
    }
    int item = item_at(m, g, at, px_w, px_h);
    if (item != m->selected) m->confirming = false;
    if (item >= 0) m->selected = item;
}

extern menu_action menu_click(menu_state *m, game_state *g, vec2s at, bool again, int px_w, int px_h) {
    int item = m->open == MENU_NONE ? -1 : item_at(m, g, at, px_w, px_h);
    if (item < 0) return ACT_NONE;
    menu_point(m, g, at, false, px_w, px_h);
    if (on_slider(m)) {
        const float along = along_bar(m, g, at.x, px_w, px_h), bracket = 1.0f / BAR_CELLS;
        m->dragging = along >= -bracket && along <= 1 + bracket;
        if (m->dragging) slide(m, along);
        return ACT_NONE;
    }
    // Elsewhere the rest of a double-click does nothing: it would delete the save, or act on the page that the first click opened.
    const bool rest = again && m->open != MENU_MACHINE && (!m->clicked || m->clicked == item + 1);
    m->clicked = item + 1;
    m->clicked_at = at;
    return rest ? ACT_NONE : activate(m, g);
}
