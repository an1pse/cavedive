#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_filesystem.h>
#include "app.h"

#define HURT_TIME 3.0f   // seconds after a hit in which the dark meter doesn't refill
#define FLINCH_DARK 0.25f // what a hit adds to the darkness effect, fading over FLINCH_TIME
#define FLINCH_TIME 0.3f

static char *save_path; // NULL in a run that doesn't save
static float hurt;      // seconds left of HURT_TIME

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

extern void save_game(void) {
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

// Puts the player at the spawn point, facing the machine, with a floor to stand on.
static void respawn(void) {
    int floor[3];
    if (spawn_floor_mend(floor)) chunk_rebuild_around(floor[0], floor[2]);
    camera_init();
    player_spawn(world_spawn_point());
}

// The machine takes its fee, the carried mineral stays in a cache at the feet, and the player starts again.
static void lose(void) {
    sound_lost();
    ivec3s fell = block_containing(player.position);
    int cache[3], units = game_apply_loss(&game);
    edit_cancel_dig();
    specters_calm();
    hurt = 0;
    respawn(); // before the drop, so that a cache can't take the place of the missing floor
    if (cache_drop(fell.x, fell.y, fell.z, units, cache)) chunk_rebuild_around(cache[0], cache[2]);
    else game.carried = units; // no room for a cache: the player keeps the mineral
}

// In claimed territory at the eye the dark meter refills. Elsewhere the lantern burns fuel, and without any light of
// the player's own the meter drains.
extern void survival_update(float dt) {
    ivec3s eye = block_containing(camera.position);
    survival_step(&game, territory_claimed(eye.x, eye.y, eye.z), hurt > 0, dt);
    hurt = fmaxf(hurt - dt, 0.0f);
    if (survival_lost(&game)) lose();
}

extern void session_hurt(void) {
    sound_specter_hit();
    survival_hit(&game);
    hurt = HURT_TIME;
}

extern float session_flinch(void) {
    return FLINCH_DARK * fmaxf(hurt - (HURT_TIME - FLINCH_TIME), 0.0f) / FLINCH_TIME;
}

// What every session starts with, once its world is in place.
static void begin(void) {
    hurt = 0;
    combat_reset();
    specters_reset((uint32_t)SDL_GetTicksNS(), player.position);
    sound_events_reset((uint32_t)SDL_GetTicksNS());
}

static void new_game(void) {
    world_generate(WORLD_SEED);
    caches.count = 0;
    placed_ladders.count = 0;
    placed_beacons.count = 0;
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

extern void session_start(void) {
    find_save_path();
    if (!load_game()) new_game();
    begin();
}

extern void session_restart(void) {
    audio_fade_out_now(); // the world's rebuild stalls the frame loop
    if (save_path && !SDL_RemovePath(save_path)) // no save to delete is fine
        SDL_Log("Couldn't delete the old save: %s", SDL_GetError());
    new_game();
    begin();
}

// Sends the whole world to the GPU, after it was replaced.
extern void upload_world(void) {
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
    audio_fade_to(1.0f, 0.3f);
}
