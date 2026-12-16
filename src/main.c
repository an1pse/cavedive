#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL_filesystem.h>
#include "gfx.h"

#define MAX_FRAME_TIME 0.1f // longest frame the game believes, so a hitch costs at most this much fuel and digging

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
static void write_screenshot(const char *path) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    unsigned char *pixels = malloc((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels);

    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); free(pixels); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y)
        fwrite(pixels + (size_t)y * w * 3, 1, (size_t)w * 3, f);
    fclose(f);
    free(pixels);
}

static char *save_path; // NULL in a run that doesn't save

// Captures and placed cameras never read or write a save, so they don't even look for the folder.
static void find_save_path(void) {
    if (getenv("CAVEDIVE_SHOT") || getenv("CAVEDIVE_CAMERA")) return;
    char *folder = SDL_GetPrefPath("an1pse", "cavedive");
    // On macOS the path comes back even if the folder couldn't be created.
    if (!folder || !SDL_GetPathInfo(folder, NULL) || SDL_asprintf(&save_path, "%ssave.bin", folder) < 0) {
        save_path = NULL;
        SDL_Log("No folder to save in, so this game won't be saved: %s", SDL_GetError());
    }
    SDL_free(folder);
}

static void save_game(void) {
    if (!save_path || save_write(save_path, player.position, camera.yaw, camera.pitch)) return;
    SDL_Log("Couldn't save the game to %s. An earlier save there is unchanged.", save_path);
}

// Keeps a save that can't be loaded, under the first free name: save.bad, then save.bad.2 and so on.
static void set_bad_save_aside(void) {
    char *bad = NULL;
    int folder = (int)(strlen(save_path) - strlen("save.bin"));
    for (int n = 1; !bad; ++n) {
        int length = n == 1 ? SDL_asprintf(&bad, "%.*ssave.bad", folder, save_path)
                            : SDL_asprintf(&bad, "%.*ssave.bad.%d", folder, save_path, n);
        if (length < 0) break;
        if (SDL_GetPathInfo(bad, NULL)) {
            SDL_free(bad);
            bad = NULL;
        }
    }
    if (bad && SDL_RenamePath(save_path, bad)) {
        SDL_Log("Couldn't load the save. It is now %s, and a new game starts.", bad);
    } else {
        SDL_Log("Couldn't load %s or move it away, so it stays and this game won't be saved: %s",
                save_path, SDL_GetError());
        SDL_free(save_path);
        save_path = NULL;
    }
    SDL_free(bad);
}

static ivec3s block_at(vec3s p) {
    return (ivec3s){ (int)floorf(p.x + 0.5f), (int)floorf(p.y + 0.5f), (int)floorf(p.z + 0.5f) };
}

static held_anim in_hand; // the sprite of what the player holds

// Shows what is in hand at once. Only later changes are animated.
static void in_hand_reset(void) {
    in_hand = (held_anim){ .shown = held_sprite(&game) };
}

// Draws what is in hand, in the light at the eye.
static void in_hand_draw(float walked, float dt, int px_w, int px_h) {
    ivec3s eye = block_at(camera.position);
    held_pose pose = held_step(&in_hand, &game, walked, edit_crosshair().kind == CROSSHAIR_DIGGING, dt);
    held_draw(pose, light_tint_at(eye.x, eye.y, eye.z, light_flicker(game.game_time)), px_w, px_h);
}

// player_update, and how many metres it moved the player over the ground.
static float walk(float dt) {
    vec3s from = player.position;
    player_update(dt);
    return hypotf(player.position.x - from.x, player.position.z - from.z);
}

// The player's own light shines from the block the eye is in.
static void carry_lamp(void) {
    ivec3s eye = block_at(camera.position);
    light_set_player(eye.x, eye.y, eye.z, game_light_level(&game));
}

// Puts the player at the spawn point, facing the machine, with a floor to stand on.
static void respawn(void) {
    int floor[3];
    if (spawn_floor_mend(floor)) chunk_rebuild_around(floor[0], floor[2]);
    camera_init();
    player_spawn(world_spawn_point());
}

// The machine takes its fee, the carried mineral stays in a cache at the feet, and the player starts again.
static void lose(void) {
    ivec3s fell = block_at(player.position);
    int cache[3], units = game_apply_loss(&game);
    edit_cancel_dig();
    respawn(); // before the drop, so that a cache can't take the place of the missing floor
    if (cache_drop(fell.x, fell.y, fell.z, units, cache)) chunk_rebuild_around(cache[0], cache[2]);
    else game.carried = units; // no room for a cache: the player keeps the mineral
}

// In claimed light at the eye the dark meter refills. Elsewhere the lantern burns fuel, and without any light of
// the player's own the meter drains.
static void survival_update(float dt) {
    ivec3s eye = block_at(camera.position);
    survival_step(&game, light_claimed(eye.x, eye.y, eye.z) >= CLAIM_LEVEL, dt);
    if (survival_lost(&game)) lose();
}

static void new_game(void) {
    world_generate(WORLD_SEED);
    caches.count = 0;
    game_new(&game);
    light_rebuild_all();
    respawn();
}

// Puts back the saved game, if there is one that can be loaded.
static bool load_game(void) {
    if (!save_path || !SDL_GetPathInfo(save_path, NULL)) return false;
    vec3s feet;
    float yaw, pitch;
    if (!save_read(save_path, &feet, &yaw, &pitch)) {
        set_bad_save_aside();
        return false;
    }
    camera_init();
    player_spawn(feet);
    camera.yaw   = fmodf(yaw, 360.0f); // a huge angle would be too coarse to turn
    camera.pitch = pitch;
    camera_point(); // a key press can aim before the first frame does this
    return true;
}

// Sends the whole world to the GPU, after it was replaced.
static void upload_world(void) {
    printf("Meshing Chunks...\n");
    light_texture_init();
    size_t vertex_count = 0;
    for (size_t i = 0; i < GRID_AREA; ++i) {
        chunk_mesh(&wrld.chunks[i]);
        chunk_upload(&wrld.chunks[i]);
        vertex_count += wrld.chunks[i].vertex_count;
    }
    printf("Chunks Built! %zu vertices. Firing up world.\n", vertex_count);
    // Mouse motion from the seconds this took must not turn the new view.
    SDL_PumpEvents();
    SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
}

static void drop_mouse_motion(void) {
    camera.mouse_dx = camera.mouse_dy = 0.0f;
}

static void open_menu(menu_kind kind) {
    edit_cancel_dig();
    menu_open(&menu, kind, &game);
}

// Everything that the menus ask for, beyond buying and selling.
static void menu_act(menu_action action) {
    switch (action) {
    case ACT_NONE:
        return;
    case ACT_SAVE_QUIT:
        window_request_close(); // closing saves
        return; // the screen stays up for the last frame
    case ACT_NEW_GAME:
        if (save_path && !SDL_RemovePath(save_path)) // no save to delete is fine
            SDL_Log("Couldn't delete the old save: %s", SDL_GetError());
        new_game();
        in_hand_reset();
        upload_world();
        break;
    case ACT_CLOSE:
        if (menu.open == MENU_MACHINE) save_game();
        break;
    }
    menu.open = MENU_NONE;
    drop_mouse_motion(); // what arrived this frame, before the key that closed the menu
}

// What is in hand decides what can be dug, so a switch ends the dig in progress. Keeping the same item doesn't.
static void hold(held_item item) {
    if (item != game.held && game_select(&game, item)) edit_cancel_dig();
}

extern void on_mouse_wheel(float y) {
    (void)y; // with two items, both directions lead to the other one
    if (menu.open != MENU_NONE) return;
    held_item before = game.held;
    game_toggle_held(&game);
    if (game.held != before) edit_cancel_dig();
}

extern void on_key_down(SDL_Scancode key) {
    if (menu.open != MENU_NONE) {
        menu_act(menu_key(&menu, &game, key));
        return;
    }
    switch (key) {
    case SDL_SCANCODE_ESCAPE: open_menu(MENU_PAUSE); break;
    case SDL_SCANCODE_E: if (edit_aims_at_machine()) open_menu(MENU_MACHINE); break;
    case SDL_SCANCODE_1: hold(HELD_TOOL); break;
    case SDL_SCANCODE_2: hold(HELD_LAMP); break;
    case SDL_SCANCODE_F: player_toggle_flying(); break;
    default: break;
    }
}

// Nobody is watching the fuel while another window has the focus. Captures go on: they must not depend on focus.
extern void on_focus_lost(void) {
    if (menu.open == MENU_NONE && !getenv("CAVEDIVE_SHOT")) open_menu(MENU_PAUSE);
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

int main(void) {
    const char *shot_path = getenv("CAVEDIVE_SHOT");
    int frame = 0;

    if (window_setup()) 
        return 1;

    shader_interface shader_interface = {0};
    voxel_shader_create(&shader_interface);
    shader_interface.atlas = atlas_load();
    ui_init(shader_interface.atlas);
    int px_w, px_h;
    window_pixel_size(&px_w, &px_h);
    post_init(px_w, px_h);

    printf("Building Chunks...\n");
    light_init();
    find_save_path();
    if (!load_game()) new_game();
    if (shot_path && !capture_aids_apply()) return 1;

    const char *camera_override = getenv("CAVEDIVE_CAMERA");
    if (camera_override) {
        vec3s eye;
        if (sscanf(camera_override, "%f,%f,%f,%f,%f", &eye.x, &eye.y, &eye.z, &camera.yaw, &camera.pitch) != 5) {
            fprintf(stderr, "CAVEDIVE_CAMERA must be \"x,y,z,yaw,pitch\"\n");
            return 1;
        }
        player_place_eye(eye);
    }
    in_hand_reset();
    upload_world();

    timer timer = { .last_frame = GET_SECONDS, .fps_window_start = GET_SECONDS };
    while (!window_should_close()) {
        event_poll();
        timer_update(&timer);
        // Captures must not depend on frame timing.
        float dt = shot_path ? 1.0f / 60.0f : fminf(timer.delta_time, MAX_FRAME_TIME);

        if (menu.open != MENU_NONE) drop_mouse_motion();
        camera_point();
        float walked = walk(dt);
        edit_update(dt);
        if (menu.open == MENU_NONE) {
            game.game_time += dt;
            survival_update(dt);
        }
        carry_lamp(); // after a loss may have moved the player
        light_texture_sync();

        post_begin();
        draw(&shader_interface, game.game_time);
        post_end(1.0f - game.dark);
        window_pixel_size(&px_w, &px_h);
        if (menu.open == MENU_NONE) {
            in_hand_draw(walked, dt, px_w, px_h);
            hud_draw(&game, edit_crosshair(), px_w, px_h);
        } else {
            screen_draw(&menu, &game, px_w, px_h);
        }
        if (shot_path && ++frame == 30) {
            write_screenshot(shot_path);
            break;
        }
        window_swap();
    }

    save_game(); // however the player quit
    close_window();
    return 0;
}
