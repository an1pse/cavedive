#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "probe.h"

#define MAX_LINES 24

static void test_machine_and_pause(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_MACHINE, &g); CHECK_NEAR(g.fuel, 0, 0); // no lantern to fill
    g.has_lantern = true; g.fuel = 3; menu_open(&m, MENU_MACHINE, &g); CHECK_NEAR(g.fuel, 300, 1e-4);
    char L[MAX_LINES][MENU_COLS]; int hl; int n = menu_lines(&m, &g, L, MAX_LINES, &hl);
    CHECK(n >= 9); CHECK(strstr(L[0], "ASSAY") != NULL); CHECK(strstr(L[hl], "SELL") != NULL);
    g.carried = 4; CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_NONE); CHECK_INT(g.credits, 20);
    menu_key(&m, &g, SDL_SCANCODE_W); CHECK_INT(m.selected, 9); // wraps to CLOSE
    CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_CLOSE);
    m.selected = 1; CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_NONE); CHECK_INT(g.tool_tier, 0); // too poor
    CHECK_INT(g.credits, 20);
    CHECK(menu_key(&m, &g, SDL_SCANCODE_E) == ACT_CLOSE);
    CHECK(menu_key(&m, &g, SDL_SCANCODE_ESCAPE) == ACT_CLOSE);
    CHECK(m.open == MENU_MACHINE); // closing is the caller's job
    g.stake = 99; g.credits = 2000; m.selected = 8; menu_key(&m, &g, SDL_SCANCODE_RETURN);
    n = menu_lines(&m, &g, L, MAX_LINES, &hl); CHECK(strstr(L[0], "THIS MACHINE IS YOURS") != NULL);
    for (int i = 0; i < n; ++i) CHECK(strlen(L[i]) < MENU_COLS);

    menu_open(&m, MENU_PAUSE, &g); m.selected = 2; CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_SAVE_QUIT);
    m.selected = 3; CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_NONE); CHECK(m.confirming);
    CHECK(menu_key(&m, &g, SDL_SCANCODE_ESCAPE) == ACT_NONE); CHECK(!m.confirming);
    menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_NEW_GAME);
    m.selected = 0; CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_CLOSE);
}

static bool has_line_with(const menu_state *m, const game_state *g, const char *a, const char *b) {
    char L[MAX_LINES][MENU_COLS]; int hl;
    int n = menu_lines(m, g, L, MAX_LINES, &hl);
    for (int i = 0; i < n; ++i) if (strstr(L[i], a) && strstr(L[i], b)) return true;
    return false;
}

// Each purchase through the keys: refused one credit short, then bought for exactly its price.
static void test_purchases(void) {
    static const int price[] = { 0, 400, 1000, 200, 40, 60, 50, 3000, 50 };
    for (int item = 1; item <= 8; ++item) {
        game_state g; game_new(&g); menu_state m = {0};
        menu_open(&m, MENU_MACHINE, &g);
        for (int i = 0; i < item; ++i) CHECK(menu_key(&m, &g, i % 2 ? SDL_SCANCODE_S : SDL_SCANCODE_DOWN) == ACT_NONE);
        CHECK_INT(m.selected, item);
        g.lamps = 0; g.held = HELD_TOOL;
        g.credits = price[item] - 1; CHECK(menu_key(&m, &g, SDL_SCANCODE_SPACE) == ACT_NONE);
        CHECK_INT(g.tool_tier + g.has_lantern + g.pack_tier + g.lamps + g.ladders + g.beacons + g.has_blade + g.stake, 0);
        CHECK_INT(g.credits, price[item] - 1); CHECK_NEAR(g.fuel, 0, 0);
        g.credits = price[item]; CHECK(menu_key(&m, &g, SDL_SCANCODE_SPACE) == ACT_NONE);
        CHECK_INT(item == 1 ? g.tool_tier : item == 2 ? g.has_lantern : item == 3 ? g.pack_tier
                : item == 4 ? g.lamps : item == 5 ? g.ladders : item == 6 ? g.beacons : item == 7 ? g.has_blade : g.stake, 1);
        CHECK_INT(g.credits, 0);
        CHECK_INT(g.tool_tier + g.has_lantern + g.pack_tier + g.lamps + g.ladders + g.beacons + g.has_blade + g.stake, 1);
        CHECK_NEAR(g.fuel, item == 2 ? 300 : 0, 1e-4); // the lantern comes full
        if (item == 5) CHECK(has_line_with(&m, &g, "LADDER (HAVE 1)", "60CR"));
        if (item == 6) CHECK(has_line_with(&m, &g, "BEACON (HAVE 1)", "50CR"));
    }
}

static void test_navigation(void) {
    game_state g; game_new(&g); menu_state m = {0};
    CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_NONE);
    menu_open(&m, MENU_MACHINE, &g);
    menu_key(&m, &g, SDL_SCANCODE_UP); CHECK_INT(m.selected, 9);
    menu_key(&m, &g, SDL_SCANCODE_DOWN); CHECK_INT(m.selected, 0);
    menu_key(&m, &g, SDL_SCANCODE_X); CHECK_INT(m.selected, 0);

    g.fuel = 3; menu_open(&m, MENU_PAUSE, &g); CHECK_NEAR(g.fuel, 3, 1e-6); // only the machine refills
    CHECK(menu_key(&m, &g, SDL_SCANCODE_E) == ACT_NONE);
    CHECK(menu_key(&m, &g, SDL_SCANCODE_ESCAPE) == ACT_CLOSE);

    // Leaving NEW GAME, or opening a menu again, asks afresh.
    menu_key(&m, &g, SDL_SCANCODE_W); CHECK_INT(m.selected, 3);
    menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.confirming);
    menu_key(&m, &g, SDL_SCANCODE_S); CHECK_INT(m.selected, 0); CHECK(!m.confirming);
    menu_key(&m, &g, SDL_SCANCODE_W); menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.confirming);
    menu_open(&m, MENU_PAUSE, &g); CHECK(!m.confirming); CHECK_INT(m.selected, 0);
}

static bool has_line(const menu_state *m, const game_state *g, const char *text) {
    char L[MAX_LINES][MENU_COLS]; int hl;
    int n = menu_lines(m, g, L, MAX_LINES, &hl);
    for (int i = 0; i < n; ++i) if (strcmp(L[i], text) == 0) return true;
    return false;
}

static bool ends_with(const char *s, const char *end) {
    size_t n = strlen(s), k = strlen(end);
    return n >= k && strcmp(s + n - k, end) == 0;
}

// Every line must fit, hold only characters the font has, and keep its end: a cut-off line would also "fit".
static void check_lines(const menu_state *m, const game_state *g) {
    char L[MAX_LINES][MENU_COLS]; int hl = -1;
    memset(L, 'x', sizeof L);
    int n = menu_lines(m, g, L, MAX_LINES, &hl);
    CHECK(n > 0 && n <= MENU_MAX_LINES); CHECK(hl >= 0 && hl < n);
    for (int i = 0; i < n; ++i) {
        CHECK(memchr(L[i], 0, MENU_COLS) != NULL);
        for (const char *c = L[i]; *c; ++c) CHECK(*c >= ' ' && *c <= '_');
        CHECK(strstr(L[i], "SHOVEL") == NULL && strstr(L[i], "HEAVY") == NULL); // the tools are drills now
    }
    if (m->open != MENU_MACHINE) return;
    CHECK(ends_with(L[hl], m->selected == 2 && g->has_lantern ? "LANTERN: OWNED"
                  : m->selected == 7 && g->has_blade ? "SEVERANCE BLADE: OWNED" : m->selected == 0 ? "CR" : m->selected == 9 ? "CLOSE"
                  : econ_next_cost(m->selected - 1, g) < 0 ? " MAXED" : "CR"));
}

// Upgrades show the tier on sale, then the last one once maxed.
static void check_upgrade_lines(const game_state *g, const char *tool, const char *lantern, const char *pack) {
    menu_state m = { .open = MENU_MACHINE };
    char L[MAX_LINES][MENU_COLS]; int hl;
    menu_lines(&m, g, L, MAX_LINES, &hl);
    CHECK(strncmp(L[hl + 1], tool, strlen(tool)) == 0);
    CHECK(strncmp(L[hl + 2], lantern, strlen(lantern)) == 0);
    CHECK(strncmp(L[hl + 3], pack, strlen(pack)) == 0);
}

static void test_lines(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_MACHINE, &g);
    g.stake = 10; g.carried = 12; g.credits = 312;
    CHECK(has_line(&m, &g, "ASSAY & EXCHANGE  STAKE 10%"));
    CHECK(has_line(&m, &g, "SELL 12 RED @ 7CR = 84CR"));
    CHECK(has_line(&m, &g, "CREDITS 312  RATE 7CR"));
    CHECK(has_line(&m, &g, "UNSPENT CREDITS ARE AT RISK IN THE DARK"));

    g.stake = 1; g.carried = 9;
    CHECK(has_line(&m, &g, "SELL 9 RED @ 5.2CR = 46CR")); CHECK(has_line(&m, &g, "CREDITS 312  RATE 5.2CR"));
    g.stake = 0;
    CHECK(has_line(&m, &g, "SELL 9 RED @ 5CR = 45CR")); CHECK(has_line(&m, &g, "CREDITS 312  RATE 5CR"));

    check_upgrade_lines(&g, "BETTER DRILL .", "LANTERN .", "PACK: CARRY 20 .");
    g.tool_tier = 1;
    check_upgrade_lines(&g, "BEST DRILL .", "LANTERN .", "PACK: CARRY 20 .");
    g.tool_tier = 0;

    static const int credits[] = { 0, 9999999 }, carried[] = { 0, 60 }, stake[] = { 0, 99, 100 }, lamps[] = { 0, 249999 };
    for (int i = 0; i < 2 * 2 * 3 * 2 * 4; ++i) {
        int tier = i / 24;
        g.credits = credits[i % 2]; g.carried = carried[i / 2 % 2]; g.stake = stake[i / 4 % 3]; g.lamps = lamps[i / 12 % 2];
        g.machine_owned = g.stake == 100;
        g.tool_tier = tier < 2 ? tier : 2; g.pack_tier = tier; g.has_lantern = tier == 3;
        g.has_blade = tier == 3; g.specters_left = SPECTERS_WILD;
        for (m.selected = 0; m.selected < 10; ++m.selected) check_lines(&m, &g);
    }
    // The last state was the longest: everything maxed.
    CHECK(has_line(&m, &g, "SELL 60 RED @ 25CR = 1500CR"));
    CHECK(has_line(&m, &g, "CREDITS 9999999  RATE 25CR  SPECTERS LEFT 60"));
    g.credits = 2147483647; g.stake = 99; CHECK(has_line(&m, &g, "CREDITS 2147483647  RATE 24.8CR  SPECTERS 60")); // not cut off
    g.credits = 9999999; g.stake = 100;
    check_upgrade_lines(&g, "BEST DRILL .", "LANTERN: OWNED", "PACK: CARRY 60 .");

    menu_open(&m, MENU_PAUSE, &g);
    for (m.selected = 0; m.selected < 4; ++m.selected) check_lines(&m, &g);
    m.selected = 3;
    CHECK(has_line(&m, &g, "NEW GAME"));
    menu_key(&m, &g, SDL_SCANCODE_RETURN); check_lines(&m, &g);
    CHECK(has_line(&m, &g, "NEW GAME? SELECT AGAIN")); CHECK(!has_line(&m, &g, "NEW GAME"));

    // Never writes past max lines.
    char L[4][MENU_COLS]; int hl;
    strcpy(L[3], "UNTOUCHED");
    menu_open(&m, MENU_MACHINE, &g);
    CHECK_INT(menu_lines(&m, &g, L, 3, &hl), 3); CHECK(strcmp(L[3], "UNTOUCHED") == 0);
    m.open = MENU_NONE; CHECK_INT(menu_lines(&m, &g, L, 3, &hl), 0);
}

// The blade follows the beacon; once bought, the specters left show in the last line.
static void test_blade_lines(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_MACHINE, &g);
    char L[MAX_LINES][MENU_COLS]; int hl;
    m.selected = 6; menu_lines(&m, &g, L, MAX_LINES, &hl);
    CHECK(strstr(L[hl], "BEACON") != NULL);
    CHECK(strstr(L[hl + 1], "SEVERANCE BLADE .") != NULL); CHECK(ends_with(L[hl + 1], "3000CR"));
    CHECK(!has_line_with(&m, &g, "SPECTERS", "LEFT"));
    g.has_blade = true; g.specters_left = 41;
    menu_lines(&m, &g, L, MAX_LINES, &hl);
    CHECK(has_line_with(&m, &g, "CREDITS 0", "SPECTERS LEFT 41")); CHECK(strcmp(L[hl + 1], "SEVERANCE BLADE: OWNED") == 0);
    CHECK(strstr(L[hl], "BEACON") != NULL);
    g.specters_left = 0; CHECK(has_line_with(&m, &g, "CREDITS", "SPECTERS LEFT 0"));
    g.lamps = 0; g.held = HELD_TOOL; menu_open(&m, MENU_MACHINE, &g);
    CHECK_INT(menu_lines(&m, &g, L, MAX_LINES, &hl), 15);
    for (m.selected = 0; m.selected < 10; ++m.selected) check_lines(&m, &g);
    menu_open(&m, MENU_PAUSE, &g); CHECK(!has_line_with(&m, &g, "SPECTERS", "LEFT"));
}

// A player with no lamp and too few credits gets one when the machine opens, and the screen says so.
static void test_spared(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_MACHINE, &g); CHECK(!m.spared); CHECK_INT(g.lamps, 1);
    CHECK(!has_line(&m, &g, "THE MACHINE SPARES YOU A LAMP"));

    g.lamps = 0; g.held = HELD_TOOL; g.credits = 10;
    menu_open(&m, MENU_MACHINE, &g); CHECK(m.spared); CHECK_INT(g.lamps, 1);
    char L[MAX_LINES][MENU_COLS]; int hl;
    menu_lines(&m, &g, L, MAX_LINES, &hl);
    CHECK(strstr(L[0], "ASSAY") != NULL); CHECK(strcmp(L[1], "THE MACHINE SPARES YOU A LAMP") == 0);
    CHECK(L[2][0] == '-'); CHECK(strstr(L[hl], "SELL") != NULL); // under the title, above the rule
    for (m.selected = 0; m.selected < 10; ++m.selected) check_lines(&m, &g);

    // It takes the place of the warning. It stays while buying, and for the owned machine.
    CHECK(!has_line_with(&m, &g, "UNSPENT", "RISK"));
    g.credits = 1000; m.selected = 2; menu_key(&m, &g, SDL_SCANCODE_RETURN);
    CHECK(g.has_lantern); CHECK_NEAR(g.fuel, 300, 1e-4);
    CHECK(m.spared); CHECK(has_line(&m, &g, "THE MACHINE SPARES YOU A LAMP")); CHECK(has_line(&m, &g, "LANTERN: OWNED"));
    g.machine_owned = true; g.stake = 100;
    CHECK(has_line(&m, &g, "THE MACHINE SPARES YOU A LAMP")); CHECK(has_line(&m, &g, "THIS MACHINE IS YOURS"));
    for (m.selected = 0; m.selected < 10; ++m.selected) check_lines(&m, &g);

    // The next opening decides afresh; the pause screen never says it.
    g.machine_owned = false; g.stake = 0; g.credits = 100;
    menu_open(&m, MENU_MACHINE, &g); CHECK(!m.spared); CHECK_INT(g.lamps, 1);
    g.lamps = 0; g.credits = 0; menu_open(&m, MENU_MACHINE, &g); CHECK(m.spared);
    menu_open(&m, MENU_PAUSE, &g); CHECK(!m.spared); CHECK(!has_line(&m, &g, "THE MACHINE SPARES YOU A LAMP"));
    m.open = MENU_MACHINE; CHECK(!has_line(&m, &g, "THE MACHINE SPARES YOU A LAMP"));
}

// At every stake, the sale pays exactly what its line says.
static void test_sale_pays_what_it_says(void) {
    for (int stake = 0; stake <= 100; ++stake)
        for (int carried = 1; carried <= 60; ++carried) {
            game_state g; game_new(&g); menu_state m = {0};
            menu_open(&m, MENU_MACHINE, &g);
            g.pack_tier = 3; g.stake = stake; g.carried = carried;
            char L[MAX_LINES][MENU_COLS]; int hl, total = -1;
            menu_lines(&m, &g, L, MAX_LINES, &hl);
            const char *equals = strchr(L[hl], '=');
            CHECK(equals && sscanf(equals, "= %dCR", &total) == 1);
            menu_key(&m, &g, SDL_SCANCODE_RETURN);
            CHECK_INT(g.credits, total);
        }
}

static void frames(int n) { for (int i = 0; i < n; ++i) player_update(1 / 60.0f); }

// The player ignores the keyboard while a menu is open, but still falls.
static void test_player_in_menu(void) {
    bool *keys = (bool *)SDL_GetKeyboardState(NULL); // the stub's own array
    world_fill(AIR);
    for (int z = 20; z <= 40; ++z) for (int x = 20; x <= 40; ++x) world_set_block(x, 20, z, STONE);
    const float floor = 20.5f;
    camera_init();

    player_spawn((vec3s){ 30, 24, 30 });
    menu_open(&menu, MENU_PAUSE, &game);
    keys[SDL_SCANCODE_W] = keys[SDL_SCANCODE_SPACE] = true;
    frames(60);
    CHECK_NEAR(player.position.x, 30, 1e-6); CHECK_NEAR(player.position.z, 30, 1e-6);
    CHECK_NEAR(player.position.y, floor, 0.01f); CHECK(player.on_ground);

    // Space may have closed the menu: it jumps only once pressed again. W walks on at once.
    menu.open = MENU_NONE;
    frames(10);
    CHECK_NEAR(player.position.y, floor, 0.01f); CHECK(player.position.z < 29.9f);
    keys[SDL_SCANCODE_SPACE] = false; frames(1);
    keys[SDL_SCANCODE_SPACE] = true; frames(5);
    CHECK(player.position.y > floor + 0.3f);

    // Opened in the middle of a jump: no drifting, and down again.
    menu_open(&menu, MENU_PAUSE, &game);
    vec3s at = player.position;
    frames(60);
    CHECK_NEAR(player.position.x, at.x, 1e-6); CHECK_NEAR(player.position.z, at.z, 1e-6);
    CHECK_NEAR(player.position.y, floor, 0.01f);

    // Flying, it hangs still.
    player_place_eye((vec3s){ 30, 30, 30 }); at = player.position;
    player.velocity = (vec3s){ 5, 5, 5 };
    frames(10);
    CHECK_NEAR(glms_vec3_distance(player.position, at), 0, 1e-6);
    menu.open = MENU_NONE;
    keys[SDL_SCANCODE_W] = keys[SDL_SCANCODE_SPACE] = false;
}

static const int SIZES[][2] = { { 1920, 1080 }, { 2560, 1440 }, { 800, 600 }, { 300, 200 }, { 1280, 720 } };
#define W 1280
#define H 720

static vec2s spot_of(menu_state m, const game_state *g, int item, int w, int h) {
    m.selected = item;
    return menu_spot(&m, g, w, h);
}

// The pixel at the middle of a cell of an item's slider. Cells -1 and 20 are just beside it.
static vec2s cell_of(const menu_state *m, const game_state *g, int item, int cell) {
    menu_layout l = menu_layout_for(m, g, W, H);
    menu_box slot = menu_slot(&l, l.first + item);
    return (vec2s){ slot.x + (cell + 0.5f) * slot.w / 20, slot.y + slot.h / 2.0f };
}

static menu_action click(menu_state *m, game_state *g, int item, bool again) {
    return menu_click(m, g, spot_of(*m, g, item, W, H), again, W, H);
}

static void test_pointer(void) {
    static const struct { menu_kind kind; int items; } screens[] = { { MENU_MACHINE, 10 }, { MENU_PAUSE, 4 }, { MENU_SETTINGS, 4 } };
    game_state g; game_new(&g); menu_state m = {0};
    CHECK(menu_click(&m, &g, (vec2s){ 5, 5 }, false, W, H) == ACT_NONE); // none is open
    // Each row is found where it is drawn, at any size, and whatever the machine says.
    for (int owned = 0; owned < 2; ++owned)
        for (int s = 0; s < 3; ++s)
            for (int z = 0; z < 5; ++z)
                for (int item = 0; item < screens[s].items; ++item) {
                    g.machine_owned = g.has_blade = owned;
                    menu_open(&m, screens[s].kind, &g);
                    const int w = SIZES[z][0], h = SIZES[z][1];
                    vec2s at = spot_of(m, &g, item, w, h);
                    CHECK(at.x > 0 && at.x < w && at.y > 0 && at.y < h);
                    m.selected = (item + 1) % screens[s].items;
                    menu_point(&m, &g, at, false, w, h); CHECK_INT(m.selected, item);
                }

    game_new(&g);
    menu_open(&m, MENU_MACHINE, &g);
    m.selected = 4;
    menu_point(&m, &g, (vec2s){ W / 2.0f, 1 }, false, W, H); CHECK_INT(m.selected, 4); // off the rows
    menu_point(&m, &g, (vec2s){ W - 1.0f, H / 2.0f }, false, W, H); CHECK_INT(m.selected, 4);
    CHECK(menu_click(&m, &g, (vec2s){ W / 2.0f, 1 }, false, W, H) == ACT_NONE); CHECK_INT(g.lamps, 1);

    g.credits = 120;
    CHECK(click(&m, &g, 4, false) == ACT_NONE); CHECK_INT(g.lamps, 2); CHECK_INT(m.selected, 4);
    click(&m, &g, 4, true); click(&m, &g, 4, true); CHECK_INT(g.lamps, 4); // fast clicks buy as many
    CHECK(click(&m, &g, 9, false) == ACT_CLOSE);

    // Buying the blade must not move the rows: more clicks at the same place buy nothing else.
    menu_open(&m, MENU_MACHINE, &g); g.credits = 3500;
    vec2s at = spot_of(m, &g, 7, W, H); at.y -= 5 * menu_layout_for(&m, &g, W, H).scale;
    menu_click(&m, &g, at, false, W, H); CHECK(g.has_blade);
    at.y += 1; menu_point(&m, &g, at, false, W, H); // the hand is never quite still
    menu_click(&m, &g, at, true, W, H); CHECK_INT(g.credits, 500); CHECK_INT(g.beacons, 0);
    menu_click(&m, &g, at, false, W, H); CHECK_INT(g.credits, 500); CHECK_INT(g.beacons, 0); // nor a slower one
    // Moving on ends that, also for the way back.
    menu_point(&m, &g, spot_of(m, &g, 5, W, H), false, W, H); CHECK_INT(m.selected, 5);
    menu_point(&m, &g, spot_of(m, &g, 6, W, H), false, W, H); CHECK_INT(m.selected, 6);
}

static void test_pointer_pause(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_PAUSE, &g);
    CHECK(click(&m, &g, 0, false) == ACT_CLOSE); CHECK(click(&m, &g, 2, false) == ACT_SAVE_QUIT);
    CHECK(click(&m, &g, 3, false) == ACT_NONE); CHECK(m.confirming);
    CHECK(click(&m, &g, 3, true) == ACT_NONE); CHECK(click(&m, &g, 3, true) == ACT_NONE); CHECK(m.confirming);
    menu_point(&m, &g, spot_of(m, &g, 3, W, H), false, W, H); CHECK(m.confirming);
    CHECK(click(&m, &g, 3, false) == ACT_NEW_GAME);
    menu_open(&m, MENU_PAUSE, &g); click(&m, &g, 3, false); // moving off cancels, onto a row or none
    menu_point(&m, &g, spot_of(m, &g, 2, W, H), false, W, H); CHECK(!m.confirming); CHECK_INT(m.selected, 2);
    click(&m, &g, 3, false); CHECK(m.confirming);
    menu_point(&m, &g, (vec2s){ W / 2.0f, 1 }, false, W, H); CHECK(!m.confirming);

    // A double-click opens the page and does nothing there; the same on the way back.
    menu_open(&m, MENU_PAUSE, &g); settings.toggle_crouch = false;
    vec2s at = spot_of(m, &g, 1, W, H);
    CHECK(menu_click(&m, &g, at, false, W, H) == ACT_NONE); CHECK(m.open == MENU_SETTINGS); CHECK_INT(m.selected, 0);
    menu_click(&m, &g, at, true, W, H); CHECK(!settings.toggle_crouch);
    menu_click(&m, &g, at, false, W, H); CHECK(settings.toggle_crouch);
    CHECK(click(&m, &g, 3, true) == ACT_SAVE_SETTINGS); // quick, but on another row
    CHECK(m.open == MENU_PAUSE); CHECK_INT(m.selected, 1);
    click(&m, &g, 3, true); CHECK(!m.confirming);
    settings.toggle_crouch = false;
}

static void test_settings(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_PAUSE, &g);
    menu_key(&m, &g, SDL_SCANCODE_S); menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.open == MENU_SETTINGS);
    CHECK(has_line(&m, &g, "SOUND VOLUME    100%"));
    CHECK(has_line(&m, &g, "CROUCH          HOLD"));
    CHECK(has_line(&m, &g, "FIELD OF VIEW     50"));
    for (m.selected = 0; m.selected < 4; ++m.selected) check_lines(&m, &g);
    m.selected = 0;

    menu_key(&m, &g, SDL_SCANCODE_D); CHECK_INT(settings.volume, 100);
    menu_key(&m, &g, SDL_SCANCODE_A); menu_key(&m, &g, SDL_SCANCODE_LEFT); CHECK_INT(settings.volume, 90);
    menu_key(&m, &g, SDL_SCANCODE_RIGHT); CHECK_INT(settings.volume, 95);
    CHECK(menu_key(&m, &g, SDL_SCANCODE_RETURN) == ACT_NONE); CHECK_INT(settings.volume, 95);
    menu_key(&m, &g, SDL_SCANCODE_S);
    menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(settings.toggle_crouch); CHECK(has_line(&m, &g, "CROUCH        TOGGLE"));
    menu_key(&m, &g, SDL_SCANCODE_A); CHECK(!settings.toggle_crouch);
    menu_key(&m, &g, SDL_SCANCODE_S);
    for (int i = 0; i < 20; ++i) menu_key(&m, &g, SDL_SCANCODE_D);
    CHECK_INT(settings.fov, 90); CHECK(has_line(&m, &g, "FIELD OF VIEW     90"));
    for (int i = 0; i < 20; ++i) menu_key(&m, &g, SDL_SCANCODE_A);
    CHECK_INT(settings.fov, 40);

    // The label over the slot only selects; a drag goes on off the row, until the button is up.
    menu_layout l = menu_layout_for(&m, &g, W, H);
    vec2s label = { cell_of(&m, &g, 0, 3).x, l.line[l.first].y + 6.0f * l.scale };
    CHECK(menu_click(&m, &g, label, false, W, H) == ACT_NONE); CHECK_INT(m.selected, 0); CHECK_INT(settings.volume, 95);
    menu_click(&m, &g, cell_of(&m, &g, 0, -1), false, W, H); CHECK_INT(settings.volume, 0);
    vec2s at = cell_of(&m, &g, 2, 10); at.x -= 4 * l.scale;
    menu_point(&m, &g, at, true, W, H); CHECK_INT(settings.volume, 50); CHECK_INT(m.selected, 0);
    menu_point(&m, &g, (vec2s){ W - 1.0f, 0 }, true, W, H); CHECK_INT(settings.volume, 100);
    menu_point(&m, &g, (vec2s){ -50, 0 }, true, W, H); CHECK_INT(settings.volume, 0);
    menu_point(&m, &g, at, false, W, H); CHECK_INT(settings.volume, 0); CHECK_INT(m.selected, 2);
    menu_click(&m, &g, at, false, W, H); CHECK_INT(settings.fov, 65);
    menu_click(&m, &g, cell_of(&m, &g, 2, 20), true, W, H); CHECK_INT(settings.fov, 90); // quick clicks still move a slider
    menu_key(&m, &g, SDL_SCANCODE_W); // a key ends the drag, or it would move another slider
    menu_point(&m, &g, cell_of(&m, &g, 0, 4), true, W, H); CHECK_INT(settings.volume, 0); CHECK_INT(settings.fov, 90);

    CHECK(menu_key(&m, &g, SDL_SCANCODE_ESCAPE) == ACT_SAVE_SETTINGS); CHECK(m.open == MENU_PAUSE); CHECK_INT(m.selected, 1);
    settings = (game_settings){ .volume = 100, .fov = 50 };
}

static void pass(menu_state *m, float seconds) {
    for (int i = 0; i < (int)(seconds * 60 + 0.5f); ++i) menu_step(m, 1 / 60.0f);
}

// How the machine takes what the player does. It only shows: what is bought or sold is settled at once.
static void test_moods(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_MACHINE, &g); CHECK_NEAR(menu_eyes(&m), 0, 1e-6);
    pass(&m, 0.1f); CHECK(menu_eyes(&m) > 0.3f && menu_eyes(&m) < 0.7f);
    pass(&m, 0.2f); CHECK_NEAR(menu_eyes(&m), 1, 1e-6);

    menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.mood == MOOD_NONE); // an empty pack is no failed purchase
    menu_key(&m, &g, SDL_SCANCODE_S); pass(&m, 0.2f); CHECK_NEAR(m.gaze, 1, 0.05f);
    menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.mood == MOOD_REFUSED);
    pass(&m, 0.3f); CHECK(menu_eyes(&m) < 0.5f && menu_eyes(&m) > 0);
    pass(&m, 0.5f); CHECK(m.mood == MOOD_NONE); CHECK_NEAR(menu_eyes(&m), 1, 1e-6);
    g.has_lantern = true; m.selected = 2; menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.mood == MOOD_NONE); // owned
    g.tool_tier = 2; m.selected = 1; menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.mood == MOOD_NONE); // maxed
    g.credits = 40; m.selected = 4; menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK_INT(g.lamps, 2); CHECK(m.mood == MOOD_NONE);

    g.carried = 8; m.selected = 0; CHECK_INT(menu_pack_shown(&m, &g), 8);
    menu_key(&m, &g, SDL_SCANCODE_RETURN); CHECK(m.mood == MOOD_SOLD); CHECK_INT(g.credits, 40);
    CHECK_INT(g.carried, 0); CHECK_INT(menu_pack_shown(&m, &g), 8);
    pass(&m, 0.2f); CHECK_INT(menu_pack_shown(&m, &g), 4); CHECK(menu_eyes(&m) > 1.1f);
    pass(&m, 0.25f); CHECK_INT(menu_pack_shown(&m, &g), 0);
    pass(&m, 0.3f); CHECK(m.mood == MOOD_NONE);

    float least = 1; // a blink, within 10 seconds
    for (int i = 0; i < 600; ++i) { menu_step(&m, 1 / 60.0f); least = fminf(least, menu_eyes(&m)); }
    CHECK(least < 0.3f);

    menu_shut(&m); CHECK(m.open == MENU_NONE); CHECK(m.shutting > 0); CHECK(menu_eyes(&m) > 0.9f);
    pass(&m, 0.1f); CHECK(menu_eyes(&m) < 0.5f); pass(&m, 0.1f); CHECK(m.shutting <= 0);
    menu_open(&m, MENU_MACHINE, &g); pass(&m, 0.3f); g.credits = 0; m.selected = 4; menu_key(&m, &g, SDL_SCANCODE_RETURN); pass(&m, 0.2f);
    menu_shut(&m); CHECK(menu_eyes(&m) < 0.5f); // they don't jump open first
    menu_open(&m, MENU_PAUSE, &g); menu_shut(&m); CHECK(m.open == MENU_NONE); CHECK(m.shutting <= 0); // only the machine has eyes
    menu_open(&m, MENU_MACHINE, &g); menu_shut(&m); menu_open(&m, MENU_PAUSE, &g); CHECK(m.shutting <= 0);
}

// Clicks where nothing is to press.
static void test_misses(void) {
    game_state g; game_new(&g); menu_state m = {0};
    menu_open(&m, MENU_PAUSE, &g); click(&m, &g, 3, false); CHECK(m.confirming);
    vec2s at = spot_of(m, &g, 3, W, H); at.x = W - 200.0f;
    CHECK(menu_click(&m, &g, at, false, W, H) == ACT_NONE); CHECK_INT(m.selected, 3);
    menu_point(&m, &g, at, false, W, H); CHECK(!m.confirming);
    CHECK(menu_click(&m, &g, at, false, W, H) == ACT_NONE); CHECK(!m.confirming);

    menu_open(&m, MENU_MACHINE, &g); g.credits = 5000; g.carried = 5;
    menu_layout l = menu_layout_for(&m, &g, W, H);
    CHECK(l.pack.h > 0); CHECK_INT(l.pack.y, l.line[l.first].y + l.line[l.first].h); CHECK_INT(l.line[l.first + 1].y, l.pack.y + l.pack.h);
    at = (vec2s){ l.pack.x + l.pack.w / 2.0f, l.pack.y + l.pack.h / 2.0f };
    CHECK(menu_click(&m, &g, at, false, W, H) == ACT_NONE); CHECK_INT(g.credits, 5000); CHECK_INT(g.carried, 5);
}

// All of a screen is in the window, at the text size that it had before it got a frame.
static void test_fits(void) {
    static const struct { int w, h, scale; } windows[] = {
        { 800, 600, 2 }, { 1280, 720, 3 }, { 1366, 768, 3 }, { 1920, 1080, 4 }, { 2560, 1440, 6 }, { 2880, 1800, 7 } };
    game_state g; game_new(&g); menu_state m = {0};
    for (int i = 0; i < 6; ++i)
        for (menu_kind k = MENU_MACHINE; k <= MENU_SETTINGS; ++k) {
            menu_open(&m, k, &g);
            menu_layout l = menu_layout_for(&m, &g, windows[i].w, windows[i].h);
            CHECK_INT(l.scale, windows[i].scale);
            CHECK(l.frame.x >= 0 && l.frame.y >= 0 && l.frame.x + l.frame.w <= windows[i].w && l.frame.y + l.frame.h <= windows[i].h);
            if (k != MENU_MACHINE) CHECK(l.frame.w <= 200 * l.scale);
            char L[MAX_LINES][MENU_COLS]; int hl;
            menu_lines(&m, &g, L, MAX_LINES, &hl);
            for (int n = 0; n < l.lines; ++n)
                CHECK(L[n][0] == '-' || l.text_x + (int)strlen(L[n]) * 8 * l.scale <= l.frame.x + l.frame.w);
            CHECK(l.line[l.lines - 1].y + l.line[l.lines - 1].h <= l.frame.y + l.frame.h);
        }
}

int main(void) {
    test_moods();
    test_misses();
    test_fits();
    test_machine_and_pause();
    test_purchases();
    test_navigation();
    test_lines();
    test_spared();
    test_blade_lines();
    test_sale_pays_what_it_says();
    test_player_in_menu();
    test_pointer();
    test_pointer_pause();
    test_settings();
    PROBE_END();
}
