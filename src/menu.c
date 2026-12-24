#include <math.h>
#include <stdio.h>
#include <string.h>
#include "vixx.h"
#include "sound.h"

#define MINERAL_NAME "RED" // placeholder; in capitals, like every line

enum { SELL, TOOL, LANTERN, PACK, BUY_LAMP, BUY_LADDER, BUY_BEACON, BUY_BLADE, STAKE, CLOSE, MACHINE_ITEMS };
enum { RESUME, SETTINGS, SAVE_QUIT, NEW_GAME, PAUSE_ITEMS };
enum { VOLUME, CROUCH, FOV, BACK, SETTINGS_ITEMS };

// Sizes are in font pixels; the scale turns them into whole screen pixels.
#define SCREEN_FONT_PIXELS 240 // screen height in font pixels, above the minimum scale
#define MIN_SCALE 2            // unless the screen doesn't fit
#define GLYPH_H 7
#define REST_RADIUS 4 // a pointer this near its last click hasn't moved on

// The machine's screen, 224 high in all.
#define FACE_W 400
#define FACE_TOP 41  // the eyes, the hood's lip and the glass above the title
#define FACE_FOOT 11 // the glass under the last line, and the lip
#define FACE_PAD 7   // beside the lines
#define ICON_COL 10  // left of the text
#define ROW_H 12
#define ROW_TEXT 3
#define RULE_H 4
#define PACK_H 8

// The panel of keys. A key's box includes its front edge.
#define PANEL_W 200
#define PANEL_MARGIN 16 // from the window's left edge
#define PANEL_PAD 8
#define PANEL_TITLE_H 14
#define KEY_PAD 4
#define KEY_H 16
#define KEY_GAP 2
#define SLIDER_KEY_H 28
#define SLOT_TOP 14 // from the top of its key
#define SLOT_H 8

// What the machine's eyes do, in seconds.
#define EYES_OPEN_TIME 0.2f
#define EYES_SHUT_TIME 0.15f
#define GAZE_RATE 30.0f // of the way to the selected row, per second
#define BLINK_EVERY 4.2f
#define BLINK_TIME 0.16f
#define MOOD_TIME 0.6f
#define MOOD_EASE 0.08f
#define EMPTYING_TIME 0.4f // of a pack just sold
#define EYES_NARROW 0.3f
#define EYES_WIDE 1.35f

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
    const int carried = g->carried;
    // The purchases come in the order of econ_kind.
    const bool refused = m->open == MENU_MACHINE && m->selected >= TOOL && m->selected <= STAKE
                      && econ_next_cost((econ_kind)(m->selected - TOOL), g) > g->credits;
    int credits = g->credits; // a sale raises them, a purchase lowers them, and what can't be afforded leaves them be
    menu_action act = ACT_NONE;
    if (m->open == MENU_MACHINE) act = machine_activate(m->selected, g);
    else if (m->open == MENU_PAUSE) act = pause_activate(m);
    else if (m->selected == BACK) act = settings_leave(m);
    else if (m->selected == CROUCH) settings.toggle_crouch = !settings.toggle_crouch;
    const bool sold = m->open == MENU_MACHINE && carried > g->carried;
    if (refused || sold) {
        m->mood = sold ? MOOD_SOLD : MOOD_REFUSED;
        m->mood_time = 0;
        m->sold = carried;
    }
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
                     : confirming ? "NEW GAME? SELECT AGAIN" : "NEW GAME";
    snprintf(out, MENU_COLS, "%s", text);
}

// The label, and the value at the slot's right end.
static void settings_item_line(char out[MENU_COLS], int item) {
    static const char *const LABEL[] = { "SOUND VOLUME", "CROUCH", "FIELD OF VIEW", "BACK" };
    char value[16] = "";
    if (item == VOLUME) snprintf(value, sizeof value, "%d%%", settings.volume);
    else if (item == CROUCH) snprintf(value, sizeof value, "%s", settings.toggle_crouch ? "TOGGLE" : "HOLD");
    else if (item == FOV) snprintf(value, sizeof value, "%d", settings.fov);
    if (*value) snprintf(out, MENU_COLS, "%s%*s", LABEL[item], MENU_SLOT_CELLS - (int)strlen(LABEL[item]), value);
    else snprintf(out, MENU_COLS, "%s", LABEL[item]);
}

// The one place that decides what the machine says. The story's lines belong here.
static const char *machine_speech(const menu_state *m, const game_state *g) {
    (void)g; // for the story: the stake, the losses to come
    if (m->spared) return "THE MACHINE SPARES YOU A LAMP";
    return "UNSPENT CREDITS ARE AT RISK IN THE DARK";
}

static void footer_line(char out[MENU_COLS], const game_state *g) {
    int n = snprintf(out, MENU_COLS, "CREDITS %d  RATE %gCR", g->credits, shown_rate(g));
    if (!g->has_blade) return;
    char left[24];
    int k = snprintf(left, sizeof left, "  SPECTERS LEFT %d", g->specters_left);
    if (n + k >= MENU_COLS) snprintf(left, sizeof left, "  SPECTERS %d", g->specters_left); // a fortune in credits
    snprintf(out + n, (size_t)(MENU_COLS - n), "%s", left);
}

extern int menu_lines(const menu_state *m, const game_state *g, char lines[][MENU_COLS], int max, int *highlight) {
    char all[MENU_MAX_LINES][MENU_COLS];
    int n = 0, items = item_count(m->open);
    bool machine = m->open == MENU_MACHINE;
    if (!items) return 0;

    if (!machine) snprintf(all[n++], MENU_COLS, m->open == MENU_PAUSE ? "PAUSED" : "SETTINGS");
    else if (g->machine_owned) snprintf(all[n++], MENU_COLS, "THIS MACHINE IS YOURS");
    else snprintf(all[n++], MENU_COLS, "ASSAY & EXCHANGE  STAKE %d%%", g->stake);
    if (machine) snprintf(all[n++], MENU_COLS, "%s", machine_speech(m, g));
    snprintf(all[n++], MENU_COLS, "%s", RULE);

    *highlight = n + m->selected;
    for (int i = 0; i < items; ++i) {
        if (machine) machine_item_line(all[n++], i, g);
        else if (m->open == MENU_PAUSE) pause_item_line(all[n++], i, m->confirming);
        else settings_item_line(all[n++], i);
    }

    if (machine) {
        snprintf(all[n++], MENU_COLS, "%s", RULE);
        footer_line(all[n++], g);
    }

    if (n > max) n = max;
    memcpy(lines, all, (size_t)n * MENU_COLS);
    return n;
}

static menu_box scaled(menu_box b, int s, int x, int y) {
    return (menu_box){ x + b.x * s, y + b.y * s, b.w * s, b.h * s };
}

extern menu_layout menu_layout_for(const menu_state *m, const game_state *g, int px_w, int px_h) {
    char lines[MENU_MAX_LINES][MENU_COLS];
    int highlight = 0, n = menu_lines(m, g, lines, MENU_MAX_LINES, &highlight);
    menu_layout l = { .lines = n, .first = highlight - m->selected };
    const bool machine = m->open == MENU_MACHINE;
    const int w = machine ? FACE_W : PANEL_W, pad = machine ? FACE_PAD : PANEL_PAD;

    // In font pixels first, from the frame's corner.
    int y = machine ? FACE_TOP : PANEL_PAD;
    for (int i = 0; i < n; ++i) {
        const int item = i - l.first;
        const bool is_item = item >= 0 && item < item_count(m->open);
        int min, max;
        int h = i == 1 + machine || (machine && i == n - 2) ? RULE_H
              : machine ? ROW_H
              : !is_item ? PANEL_TITLE_H
              : m->open == MENU_SETTINGS && slider(item, &min, &max) ? SLIDER_KEY_H : KEY_H;
        l.line[i] = (menu_box){ pad, y, w - 2 * pad, h };
        y += h + (is_item && !machine ? KEY_GAP : 0);
        if (machine && item == SELL) {
            l.pack = (menu_box){ pad, y, w - 2 * pad, PACK_H };
            y += PACK_H;
        }
    }
    const int height = y + (machine ? FACE_FOOT : PANEL_PAD - KEY_GAP);

    int s = px_h / SCREEN_FONT_PIXELS;
    if (s < MIN_SCALE) s = MIN_SCALE;
    while (s > 1 && ((machine ? FACE_W : PANEL_MARGIN + PANEL_W) * s > px_w || height * s > px_h)) --s;
    const int left = machine ? (px_w - w * s) / 2 : PANEL_MARGIN * s, top = (px_h - height * s) / 2;
    for (int i = 0; i < n; ++i) l.line[i] = scaled(l.line[i], s, left, top);
    l.pack = scaled(l.pack, s, left, top);
    l.frame = (menu_box){ left, top, w * s, height * s };
    l.scale = s;
    l.text_x = left + (pad + (machine ? ICON_COL : KEY_PAD)) * s;
    l.text_dy = ROW_TEXT * s;
    return l;
}

extern menu_box menu_slot(const menu_layout *l, int line) {
    return (menu_box){ l->text_x, l->line[line].y + SLOT_TOP * l->scale, MENU_SLOT_CELLS * FONT_CELL * l->scale, SLOT_H * l->scale };
}

extern vec2s menu_spot(const menu_state *m, const game_state *g, int px_w, int px_h) {
    menu_layout l = menu_layout_for(m, g, px_w, px_h);
    menu_box b = l.line[l.first + m->selected];
    return (vec2s){ b.x + b.w / 2.0f, b.y + l.text_dy + GLYPH_H * l.scale / 2.0f };
}

static bool inside(menu_box b, vec2s at) {
    return at.x >= b.x && at.x < b.x + b.w && at.y >= b.y && at.y < b.y + b.h;
}

// The item drawn at a pixel, or -1.
static int item_at(const menu_state *m, const game_state *g, vec2s at, int px_w, int px_h) {
    menu_layout l = menu_layout_for(m, g, px_w, px_h);
    for (int i = 0; i < item_count(m->open); ++i)
        if (inside(l.line[l.first + i], at)) return i;
    return -1;
}

static menu_box selected_slot(const menu_state *m, const game_state *g, int px_w, int px_h) {
    menu_layout l = menu_layout_for(m, g, px_w, px_h);
    return menu_slot(&l, l.first + m->selected);
}

// How far along the selected slider's slot a pixel is: 0 to 1 on it, and beyond its ends less or more.
static float along_slot(const menu_state *m, const game_state *g, float x, int px_w, int px_h) {
    menu_box slot = selected_slot(m, g, px_w, px_h);
    return (x - slot.x) / slot.w;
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
        slide(m, along_slot(m, g, at.x, px_w, px_h));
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
        const float along = along_slot(m, g, at.x, px_w, px_h), end = 1.0f / MENU_SLOT_CELLS;
        m->dragging = along >= -end && along <= 1 + end && at.y >= selected_slot(m, g, px_w, px_h).y;
        if (m->dragging) slide(m, along);
        return ACT_NONE;
    }
    // Elsewhere the rest of a double-click does nothing: it would delete the save, or act on the page that the first click opened.
    const bool rest = again && m->open != MENU_MACHINE && (!m->clicked || m->clicked == item + 1);
    m->clicked = item + 1;
    m->clicked_at = at;
    return rest ? ACT_NONE : activate(m, g);
}

extern void menu_step(menu_state *m, float dt) {
    m->shutting = fmaxf(m->shutting - dt, 0);
    if (m->open == MENU_NONE) return;
    m->time += dt;
    m->gaze += (m->selected - m->gaze) * fminf(dt * GAZE_RATE, 1);
    m->mood_time += dt;
    if (m->mood_time >= MOOD_TIME) m->mood = MOOD_NONE;
}

extern void menu_shut(menu_state *m) {
    m->shut_from = menu_eyes(m);
    m->shutting = m->open == MENU_MACHINE ? EYES_SHUT_TIME : 0;
    m->open = MENU_NONE;
}

extern float menu_eyes(const menu_state *m) {
    if (m->shutting > 0) return m->shut_from * m->shutting / EYES_SHUT_TIME;
    if (m->time < EYES_OPEN_TIME) return m->time / EYES_OPEN_TIME;
    if (m->mood != MOOD_NONE) {
        float eased = fminf(fminf(m->mood_time, MOOD_TIME - m->mood_time) / MOOD_EASE, 1);
        return 1 + ((m->mood == MOOD_SOLD ? EYES_WIDE : EYES_NARROW) - 1) * eased;
    }
    float blink = fmodf(m->time, BLINK_EVERY) - (BLINK_EVERY - BLINK_TIME);
    return blink > 0 ? fabsf(blink / BLINK_TIME * 2 - 1) : 1;
}

extern int menu_pack_shown(const menu_state *m, const game_state *g) {
    if (m->mood != MOOD_SOLD || m->mood_time >= EMPTYING_TIME) return g->carried;
    return (int)ceilf(m->sold * (1 - m->mood_time / EMPTYING_TIME) - 0.001f);
}
