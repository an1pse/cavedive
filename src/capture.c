#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

#define SHOT_FRAMES 30 // how many frames a capture draws before it is written

// Debug aids:
//   CAVEDIVE_SHOT=out.ppm              save the back buffer after 30 frames and exit
//   CAVEDIVE_CAMERA="x,y,z,yaw,pitch"  override the spawn camera
//   CAVEDIVE_DARK=<0..1>               with CAVEDIVE_SHOT: tool in hand, no lantern, and the dark meter at this value
//   CAVEDIVE_LADDERS=<0..99>           with CAVEDIVE_SHOT: how many ladders are in stock
//   CAVEDIVE_BEACONS=<0..99>           with CAVEDIVE_SHOT: how many beacons are in stock
//   CAVEDIVE_HELD=tool|lamp|ladder|beacon  with CAVEDIVE_SHOT: what is in hand; a ladder needs CAVEDIVE_LADDERS, a beacon
//                                      CAVEDIVE_BEACONS
//   CAVEDIVE_TOOL=0|1|2                with CAVEDIVE_SHOT: the tool's tier
//   CAVEDIVE_LANTERN=1                 with CAVEDIVE_SHOT: wear the lantern, full
//   CAVEDIVE_LADDER_DEMO=1             with CAVEDIVE_SHOT: a ladder of each form, beside the machine's room
//   CAVEDIVE_BEACON_DEMO=1             with CAVEDIVE_SHOT: three beacons, colours 0 to 2, on the floor of the machine's room
//   CAVEDIVE_OBJECT_DEMO=1             with CAVEDIVE_SHOT: a lamp, a cache of 3 units and a beacon on the floor of the machine's room
//   CAVEDIVE_MENU=machine|pause|settings  with CAVEDIVE_SHOT: start with that screen open
//   CAVEDIVE_SPECTER="x,y,z,yaw,calm|hunting|burning|dying"  with CAVEDIVE_SHOT: one specter with its foot there, held still
//                                      in that state. A capture holds no other.
//   CAVEDIVE_HOT=<0..1>                with CAVEDIVE_SHOT: the drill overheated, with this much of its cooling left
//   CAVEDIVE_BEAM=1                    with CAVEDIVE_SHOT: the drill's beam is on, as if it dug what is under the crosshair
//   CAVEDIVE_BLADE=1|swing             with CAVEDIVE_SHOT: the Severance Blade is owned; swing: held halfway through a swing
//   CAVEDIVE_STAKE=<0..100>            with CAVEDIVE_SHOT: percent of the machine owned
//   CAVEDIVE_CREDITS=<0..9999999>      with CAVEDIVE_SHOT
//   CAVEDIVE_CARRIED=<0..60>           with CAVEDIVE_SHOT: agate in the pack, which is the smallest that holds it
//   CAVEDIVE_PRESS=<0..9>              with CAVEDIVE_MENU: Enter is pressed on this item, counted from the top
//   CAVEDIVE_NO_UI=1                  with CAVEDIVE_SHOT: no HUD and no menu, to compare the world alone
//   CAVEDIVE_DEBUG=1                   F toggles flying, middle click places stone, and with no menu open:
//                                        K  a calm specter 12 steps away, one that the count of those left doesn't include
//                                        B  the Severance Blade is owned
//                                        C  5,000 CR more
//                                        T  the stake at 100%, or again: back to 0
// CAVEDIVE_DARK applies first, then LADDERS and BEACONS, HELD, TOOL, HOT, BLADE and LANTERN change what they name, so they combine.
// Runs with CAVEDIVE_SHOT or CAVEDIVE_CAMERA never load or write a save.
extern bool capture_active(void) {
    return getenv("CAVEDIVE_SHOT") != NULL;
}

extern bool capture_hides_ui(void) {
    return capture_active() && getenv("CAVEDIVE_NO_UI") != NULL;
}

extern bool capture_beam(void) {
    return capture_active() && getenv("CAVEDIVE_BEAM") != NULL;
}

extern bool run_may_save(void) {
    return !getenv("CAVEDIVE_SHOT") && !getenv("CAVEDIVE_CAMERA");
}

static bool write_screenshot(const char *path) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    arena_mark mark = scratch_begin();
    unsigned char *pixels = arena_alloc(&scratch, (size_t)w * h, 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels);

    FILE *f = fopen(path, "wb");
    bool ok = f && fprintf(f, "P6\n%d %d\n255\n", w, h) > 0;
    for (int y = h - 1; ok && y >= 0; --y)
        ok = fwrite(pixels + (size_t)y * w * 3, 1, (size_t)w * 3, f) == (size_t)w * 3;
    if (f && fclose(f) != 0) ok = false; // the last bytes may only be written now
    if (!ok) perror(path);
    scratch_end(mark);
    return ok;
}

static void fill_box(int x0, int y0, int z0, int x1, int y1, int z1, block_type b) {
    for (int z = z0; z <= z1; ++z)
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) world_write_block(x, y, z, b);
}

// The scene of CAVEDIVE_LADDER_DEMO, seen looking towards +x: a floor at y = 44, a trench across it, and behind the trench
// a wall with a ledge. The ladders come from a stock of their own, and play's own functions plan and place them.
// False if one doesn't fit.
static bool ladder_demo_build(void) {
    fill_box(264, 36, 244, 290, 58, 266, STONE); // whatever the cave has there
    fill_box(267, 45, 248, 281, 54, 262, AIR);   // the chamber
    fill_box(274, 40, 248, 278, 44, 262, AIR);   // the trench, 5 wide and 5 deep
    fill_box(282, 50, 248, 286, 54, 262, AIR);   // over the ledge
    world_write_block(280, 45, 252, LAMP);
    world_write_block(276, 40, 255, LAMP);
    world_write_block(283, 50, 257, LAMP);
    light_rebuild_all();

    static const struct { vec3s feet, front; ladder_form form; } clicks[] = {
        { { 273, 44.501f, 251 }, {  1,  0,    0 }, LADDER_ACROSS }, // over the trench
        { { 279, 44.501f, 257 }, { -0.1f, -1, 0 }, LADDER_DOWN },   // down its far side
        { { 280, 44.501f, 254 }, {  1,  0,    0 }, LADDER_UP },     // up to the ledge
    };
    const int n = sizeof clicks / sizeof *clicks;
    game_state builder = { .ladders = n };
    for (int i = 0; i < n; ++i) {
        const vec3s eye = glms_vec3_add(clicks[i].feet, (vec3s){ 0, 1.62f, 0 });
        const ladder_plan plan = ladder_plan_for(eye, glms_vec3_normalize(clicks[i].front), clicks[i].feet);
        if (plan.form != clicks[i].form || !ladder_place(&builder, &plan)) return false;
    }
    return true;
}

// The scene of CAVEDIVE_BEACON_DEMO: three beacons on the floor, north of the spawn point, so that a camera on the room's
// south side sees them ahead. They come from a stock of their own, through the play's own beacon_place.
// False if one doesn't fit.
static bool beacon_demo_build(void) {
    static const int floor_cells[][2] = { { 253, 255 }, { 259, 254 }, { 256, 254 } }; // x, z; the floor is layer 44
    const int n = sizeof floor_cells / sizeof *floor_cells;
    game_state builder = { .beacons = n };
    for (int i = 0; i < n; ++i) {
        const voxel_hit hit = { .hit = true, .block = { floor_cells[i][0], 44, floor_cells[i][1] }, .normal = { 0, 1, 0 } };
        if (!beacon_place(&builder, &hit)) return false;
    }
    return true;
}

// The scene of CAVEDIVE_OBJECT_DEMO: a lamp, a cache and a beacon in a row on the floor, south of the machine, for a camera
// on the room's south side. Play's own place_lamp, cache_drop and beacon_place put them there. False if one doesn't fit.
static bool object_demo_build(void) {
    game_state builder = { .lamps = 1, .beacons = 1 };
    const voxel_hit lamp = { .hit = true, .block = { 254, 44, 257 }, .normal = { 0, 1, 0 } };
    const voxel_hit beacon = { .hit = true, .block = { 258, 44, 257 }, .normal = { 0, 1, 0 } };
    int cache[3];
    return place_lamp(&builder, &lamp) && cache_drop(256, 45, 257, 3, cache) && beacon_place(&builder, &beacon);
}

// Reads a whole number from 0 to 99 for a stock; reports and returns false for anything else.
static bool stock_parse(const char *name, const char *text, int *out) {
    const size_t digits = strspn(text, "0123456789");
    if (digits < 1 || digits > 2 || text[digits]) {
        fprintf(stderr, "%s must be a whole number from 0 to 99\n", name);
        return false;
    }
    *out = atoi(text);
    return true;
}

// Whether a variable that can only be 1 is set; reports and returns false for any other value.
static bool flag_parse(const char *name, bool *on) {
    const char *text = getenv(name);
    *on = text != NULL;
    if (!text || strcmp(text, "1") == 0) return true;
    fprintf(stderr, "%s must be 1\n", name);
    return false;
}

// The specter of CAVEDIVE_SPECTER. False if the text makes no sense.
static bool specter_parse(const char *text) {
    static const struct { const char *name; specter_mood mood; float anger, burn, dying; } states[] = {
        { "calm", SPECTER_CALM, 0, 0, 0 }, { "hunting", SPECTER_HUNTING, 1, 0, 0 },
        { "burning", SPECTER_HUNTING, 1, 2, 0 }, { "dying", SPECTER_DYING, 1, 0, 0.3f },
    };
    vec3s at;
    float yaw;
    char word[8];
    int end = 0;
    if (sscanf(text, "%f,%f,%f,%f,%7[a-z]%n", &at.x, &at.y, &at.z, &yaw, word, &end) != 5 || text[end]) return false;
    for (size_t i = 0; i < sizeof states / sizeof *states; ++i) {
        if (strcmp(word, states[i].name) != 0) continue;
        specter *s = specter_add(at, states[i].mood);
        s->yaw = yaw;
        s->anger = states[i].anger;
        s->burn = states[i].burn;
        s->dying = states[i].dying;
        s->held = true;
        return true;
    }
    return false;
}

// A whole number from 0 to max. Without the variable, *value stays.
static bool number_parse(const char *name, int max, int *value) {
    const char *text = getenv(name);
    if (!text) return true;
    char *end;
    long n = strtol(text, &end, 10);
    if (end == text || *end || n < 0 || n > max) {
        fprintf(stderr, "%s must be a whole number from 0 to %d\n", name, max);
        return false;
    }
    *value = (int)n;
    return true;
}

// Sets up the state that a capture asks for. A value that makes no sense is reported, and returns false.
static bool capture_aids_apply(void) {
    const char *dark = getenv("CAVEDIVE_DARK"), *held = getenv("CAVEDIVE_HELD"), *tool = getenv("CAVEDIVE_TOOL");
    const char *ladders = getenv("CAVEDIVE_LADDERS"), *beacons = getenv("CAVEDIVE_BEACONS"), *screen = getenv("CAVEDIVE_MENU");
    const char *hot = getenv("CAVEDIVE_HOT"), *blade = getenv("CAVEDIVE_BLADE");
    bool on;
    if (dark) {
        char *end;
        float value = strtof(dark, &end);
        if (end == dark || *end || !(value >= 0 && value <= 1)) {
            fprintf(stderr, "CAVEDIVE_DARK must be a number from 0 to 1\n");
            return false;
        }
        game.held = HELD_TOOL;
        game.has_lantern = false;
        game.fuel = 0;
        game.dark = value;
    }
    if (ladders && !stock_parse("CAVEDIVE_LADDERS", ladders, &game.ladders)) return false;
    if (beacons && !stock_parse("CAVEDIVE_BEACONS", beacons, &game.beacons)) return false;
    if (held) {
        if (strcmp(held, "tool") == 0) game_select(&game, HELD_TOOL);
        else if (strcmp(held, "lamp") == 0) game_select(&game, HELD_LAMP); // a new game has one
        else if (strcmp(held, "ladder") == 0) {
            if (!game_select(&game, HELD_LADDER)) {
                fprintf(stderr, "CAVEDIVE_HELD=ladder needs CAVEDIVE_LADDERS of at least 1\n");
                return false;
            }
        } else if (strcmp(held, "beacon") == 0) {
            if (!game_select(&game, HELD_BEACON)) {
                fprintf(stderr, "CAVEDIVE_HELD=beacon needs CAVEDIVE_BEACONS of at least 1\n");
                return false;
            }
        } else {
            fprintf(stderr, "CAVEDIVE_HELD must be tool, lamp, ladder or beacon\n");
            return false;
        }
    }
    if (tool) {
        if (tool[0] < '0' || tool[0] >= '0' + TOOL_TIERS || tool[1]) {
            fprintf(stderr, "CAVEDIVE_TOOL must be a whole number from 0 to %d\n", TOOL_TIERS - 1);
            return false;
        }
        game.tool_tier = tool[0] - '0';
    }
    if (hot) {
        char *end;
        float value = strtof(hot, &end);
        if (end == hot || *end || !(value >= 0 && value <= 1)) {
            fprintf(stderr, "CAVEDIVE_HOT must be a number from 0 to 1\n");
            return false;
        }
        combat.tier = game.tool_tier; // or the first frame would take it for a new drill, and cool it
        combat.hot = value * OVERHEAT_TIME;
    }
    if (blade) {
        if (strcmp(blade, "swing") == 0) {
            combat.swing = SWING_TIME / 2;
            combat.swing_held = true;
        } else if (strcmp(blade, "1") != 0) {
            fprintf(stderr, "CAVEDIVE_BLADE must be 1 or swing\n");
            return false;
        }
        game.has_blade = true;
    }
    if (!flag_parse("CAVEDIVE_LANTERN", &on)) return false;
    if (on) {
        game.has_lantern = true;
        game.fuel = game_fuel_max(&game);
    }
    if (!flag_parse("CAVEDIVE_LADDER_DEMO", &on)) return false;
    if (on) {
        if (!ladder_demo_build()) {
            fprintf(stderr, "CAVEDIVE_LADDER_DEMO: a ladder doesn't fit its scene\n");
            return false;
        }
    }
    if (!flag_parse("CAVEDIVE_BEACON_DEMO", &on)) return false;
    if (on) {
        if (!beacon_demo_build()) {
            fprintf(stderr, "CAVEDIVE_BEACON_DEMO: a beacon doesn't fit its scene\n");
            return false;
        }
    }
    if (!flag_parse("CAVEDIVE_OBJECT_DEMO", &on)) return false;
    if (on) {
        if (!object_demo_build()) {
            fprintf(stderr, "CAVEDIVE_OBJECT_DEMO: an object doesn't fit its scene\n");
            return false;
        }
    }
    if (!number_parse("CAVEDIVE_STAKE", 100, &game.stake) || !number_parse("CAVEDIVE_CREDITS", 9999999, &game.credits)
        || !number_parse("CAVEDIVE_CARRIED", 60, &game.carried)) return false;
    game.machine_owned = game.stake == 100;
    while (game.carried > game_capacity(&game)) ++game.pack_tier;
    const char *specter_at = getenv("CAVEDIVE_SPECTER");
    if (specter_at && !specter_parse(specter_at)) {
        fprintf(stderr, "CAVEDIVE_SPECTER must be \"x,y,z,yaw,calm|hunting|burning|dying\"\n");
        return false;
    }
    if (screen) {
        if (strcmp(screen, "machine") == 0) open_menu(MENU_MACHINE);
        else if (strcmp(screen, "pause") == 0) open_menu(MENU_PAUSE);
        else if (strcmp(screen, "settings") == 0) open_menu(MENU_SETTINGS);
        else {
            fprintf(stderr, "CAVEDIVE_MENU must be machine, pause or settings\n");
            return false;
        }
        int press = -1;
        if (!number_parse("CAVEDIVE_PRESS", 9, &press)) return false;
        for (int i = 0; i < press; ++i) menu_key(&menu, &game, SDL_SCANCODE_S);
        if (press >= 0) menu_key(&menu, &game, SDL_SCANCODE_RETURN);
    }
    return true;
}

static bool camera_override_apply(void) {
    const char *camera_override = getenv("CAVEDIVE_CAMERA");
    if (!camera_override) return true;
    vec3s eye;
    if (sscanf(camera_override, "%f,%f,%f,%f,%f", &eye.x, &eye.y, &eye.z, &camera.yaw, &camera.pitch) != 5) {
        fprintf(stderr, "CAVEDIVE_CAMERA must be \"x,y,z,yaw,pitch\"\n");
        return false;
    }
    player_place_eye(eye);
    return true;
}

extern bool capture_setup(void) {
    if (capture_active()) {
        specters_clear(); // only the one a capture asks for
        if (!capture_aids_apply()) return false;
    }
    return camera_override_apply();
}

extern bool capture_frame(void) {
    static int frame;
    if (!capture_active() || ++frame < SHOT_FRAMES) return false;
    if (!write_screenshot(getenv("CAVEDIVE_SHOT"))) exit(EXIT_FAILURE); // so that captures.sh stops
    return true;
}
