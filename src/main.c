#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_filesystem.h>
#include "app.h"

#define MAX_FRAME_TIME 0.1f // longest frame the game believes, so a hitch costs at most this much fuel and digging

static char *save_path; // NULL in a run that doesn't save

// Captures and placed cameras never read or write a save, so they don't even look for the folder.
static void find_save_path(void) {
    if (!run_may_save()) return;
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

extern void open_menu(menu_kind kind) {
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
    if (menu.open == MENU_NONE && !capture_active()) open_menu(MENU_PAUSE);
}

int main(void) {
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
    if (!capture_setup()) return 1;
    in_hand_reset();
    upload_world();

    timer timer = { .last_frame = GET_SECONDS, .fps_window_start = GET_SECONDS };
    while (!window_should_close()) {
        event_poll();
        timer_update(&timer);
        // Captures must not depend on frame timing.
        float dt = capture_active() ? 1.0f / 60.0f : fminf(timer.delta_time, MAX_FRAME_TIME);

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
        if (capture_frame()) break;
        window_swap();
    }

    save_game(); // however the player quit
    close_window();
    return 0;
}
