#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

#define SHOT_FRAMES 30 // how many frames a capture draws before it is written

// Debug aids:
//   CAVEDIVE_SHOT=out.ppm              save the back buffer after 30 frames and exit
//   CAVEDIVE_CAMERA="x,y,z,yaw,pitch"  override the spawn camera
//   CAVEDIVE_DARK=<0..1>               with CAVEDIVE_SHOT: tool in hand, no lantern, and the dark meter at this value
//   CAVEDIVE_HELD=tool|lamp            with CAVEDIVE_SHOT: what is in hand
//   CAVEDIVE_TOOL=0|1|2                with CAVEDIVE_SHOT: the tool's tier
//   CAVEDIVE_LANTERN=1                 with CAVEDIVE_SHOT: wear the lantern, full
//   CAVEDIVE_MENU=machine|pause        with CAVEDIVE_SHOT: start with that screen open
//   CAVEDIVE_DEBUG=1                   F toggles flying, middle click places stone
// CAVEDIVE_DARK applies first, then HELD, TOOL and LANTERN change what they name, so they combine.
// Runs with CAVEDIVE_SHOT or CAVEDIVE_CAMERA never load or write a save.
extern bool capture_active(void) {
    return getenv("CAVEDIVE_SHOT") != NULL;
}

extern bool run_may_save(void) {
    return !getenv("CAVEDIVE_SHOT") && !getenv("CAVEDIVE_CAMERA");
}

static void write_screenshot(const char *path) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    arena_mark mark = scratch_begin();
    unsigned char *pixels = arena_alloc(&scratch, (size_t)w * h, 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels);

    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); scratch_end(mark); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y)
        fwrite(pixels + (size_t)y * w * 3, 1, (size_t)w * 3, f);
    fclose(f);
    scratch_end(mark);
}

// Sets up the state that a capture asks for. A value that makes no sense is reported, and returns false.
static bool capture_aids_apply(void) {
    const char *dark = getenv("CAVEDIVE_DARK"), *held = getenv("CAVEDIVE_HELD"), *tool = getenv("CAVEDIVE_TOOL");
    const char *lantern = getenv("CAVEDIVE_LANTERN"), *screen = getenv("CAVEDIVE_MENU");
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
    if (held) {
        if (strcmp(held, "tool") == 0) game_select(&game, HELD_TOOL);
        else if (strcmp(held, "lamp") == 0) game_select(&game, HELD_LAMP); // a new game has one
        else {
            fprintf(stderr, "CAVEDIVE_HELD must be tool or lamp\n");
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
    if (lantern) {
        if (strcmp(lantern, "1") != 0) {
            fprintf(stderr, "CAVEDIVE_LANTERN must be 1\n");
            return false;
        }
        game.has_lantern = true;
        game.fuel = game_fuel_max(&game);
    }
    if (screen) {
        if (strcmp(screen, "machine") == 0) open_menu(MENU_MACHINE);
        else if (strcmp(screen, "pause") == 0) open_menu(MENU_PAUSE);
        else {
            fprintf(stderr, "CAVEDIVE_MENU must be machine or pause\n");
            return false;
        }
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
    if (capture_active() && !capture_aids_apply()) return false;
    return camera_override_apply();
}

extern bool capture_frame(void) {
    static int frame;
    if (!capture_active() || ++frame < SHOT_FRAMES) return false;
    write_screenshot(getenv("CAVEDIVE_SHOT"));
    return true;
}
