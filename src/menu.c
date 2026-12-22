#include <stdio.h>
#include <string.h>
#include "vixx.h"
#include "sound.h"

#define MINERAL_NAME "RED" // placeholder; in capitals, like every line
#define SPARED_LINE "THE MACHINE SPARES YOU A LAMP"

enum { SELL, TOOL, LANTERN, PACK, BUY_LAMP, BUY_LADDER, BUY_BEACON, BUY_BLADE, STAKE, CLOSE, MACHINE_ITEMS };
enum { RESUME, SAVE_QUIT, NEW_GAME, PAUSE_ITEMS };

static const char *const TOOL_NAME[] = { "DRILL", "BETTER DRILL", "BEST DRILL" };
_Static_assert(sizeof TOOL_NAME / sizeof *TOOL_NAME == TOOL_TIERS, "one name per tool tier");

static const char RULE[] = "-----------------------------------------------";
static const char DOTS[] = "...............................................";
_Static_assert(sizeof RULE == MENU_COLS && sizeof DOTS == MENU_COLS, "both span a whole line");

menu_state menu;

static int item_count(menu_kind k) {
    return k == MENU_MACHINE ? MACHINE_ITEMS : k == MENU_PAUSE ? PAUSE_ITEMS : 0;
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
    case SAVE_QUIT: return ACT_SAVE_QUIT;
    case NEW_GAME:
        m->confirming = !m->confirming;
        return m->confirming ? ACT_NONE : ACT_NEW_GAME;
    }
    return ACT_NONE;
}

static void move_selection(menu_state *m, int by) {
    int n = item_count(m->open);
    m->selected = (m->selected + by + n) % n;
    m->confirming = false;
}

extern menu_action menu_key(menu_state *m, game_state *g, SDL_Scancode key) {
    if (m->open == MENU_NONE) return ACT_NONE;
    switch (key) {
    case SDL_SCANCODE_W: case SDL_SCANCODE_UP:   move_selection(m, -1); sound_menu(MENU_SOUND_KEY); break;
    case SDL_SCANCODE_S: case SDL_SCANCODE_DOWN: move_selection(m, 1); sound_menu(MENU_SOUND_KEY); break;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_SPACE: {
        int credits = g->credits; // a sale raises them, a purchase lowers them, and what can't be afforded leaves them be
        menu_action act = m->open == MENU_MACHINE ? machine_activate(m->selected, g) : pause_activate(m);
        sound_menu(g->credits > credits ? MENU_SOUND_SELL : g->credits < credits ? MENU_SOUND_BUY : MENU_SOUND_KEY);
        return act;
    }
    case SDL_SCANCODE_E:
        if (m->open != MENU_MACHINE) return ACT_NONE;
        sound_menu(MENU_SOUND_KEY);
        return ACT_CLOSE;
    case SDL_SCANCODE_ESCAPE:
        sound_menu(MENU_SOUND_KEY);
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
                     : item == SAVE_QUIT ? "SAVE AND QUIT"
                     : confirming ? "NEW GAME? ENTER TO CONFIRM" : "NEW GAME";
    snprintf(out, MENU_COLS, "%s", text);
}

extern int menu_lines(const menu_state *m, const game_state *g, char lines[][MENU_COLS], int max, int *highlight) {
    char all[MENU_MAX_LINES][MENU_COLS];
    int n = 0, items = item_count(m->open);
    bool machine = m->open == MENU_MACHINE;
    if (!items) return 0;

    if (!machine) snprintf(all[n++], MENU_COLS, "PAUSED");
    else if (g->machine_owned) snprintf(all[n++], MENU_COLS, "THIS MACHINE IS YOURS");
    else snprintf(all[n++], MENU_COLS, "ASSAY & EXCHANGE  STAKE %d%%", g->stake);
    if (machine && g->has_blade) snprintf(all[n++], MENU_COLS, "SPECTERS LEFT %d", g->specters_left);
    if (machine && m->spared) snprintf(all[n++], MENU_COLS, "%s", SPARED_LINE);
    snprintf(all[n++], MENU_COLS, "%s", RULE);

    *highlight = n + m->selected;
    for (int i = 0; i < items; ++i) {
        if (machine) machine_item_line(all[n++], i, g);
        else pause_item_line(all[n++], i, m->confirming);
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
