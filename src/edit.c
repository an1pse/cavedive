#include "vixx.h"

#define REACH 6.0f

static dig_state digging;

static void chunk_rebuild_around(int x, int z) {
    vx_chunk *affected[3];
    size_t n = world_affected_chunks(x, z, affected);
    for (size_t i = 0; i < n; ++i) {
        chunk_mesh(affected[i]);
        chunk_upload(affected[i]);
    }
}

static voxel_hit aim(void) {
    return world_raycast(camera.position, camera.front, REACH);
}

// Holding the left button digs the block under the crosshair.
extern void edit_update(float dt) {
    bool held = SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK;
    voxel_hit hit = aim();
    if (dig_step(&digging, &game, &hit, held, dt) == DIG_BROKE)
        chunk_rebuild_around(hit.block[0], hit.block[2]);
}

// Right click places a lamp against the face under the crosshair; with the debug switch, middle click places stone.
extern void on_mouse_button(Uint8 button) {
    voxel_hit hit = aim();
    bool placed = false;
    if (button == SDL_BUTTON_RIGHT) placed = place_lamp(&game, &hit);
    else if (button == SDL_BUTTON_MIDDLE && debug_enabled()) placed = place_block(&hit, STONE);
    if (placed) chunk_rebuild_around(hit.block[0] + hit.normal[0], hit.block[2] + hit.normal[2]);
}
