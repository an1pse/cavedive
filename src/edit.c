#include "gfx.h"

#define REACH 6.0f

static dig_state digging;
static crosshair_kind crosshair;

extern void chunk_rebuild_around(int x, int z) {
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

extern void edit_cancel_dig(void) {
    digging = (dig_state){0};
    crosshair = CROSSHAIR_IDLE;
}

extern crosshair_state edit_crosshair(void) {
    return (crosshair_state){ .kind = crosshair, .progress = digging.progress };
}

extern bool edit_aims_at_machine(void) {
    voxel_hit hit = world_raycast_solid(camera.position, camera.front, REACH);
    return hit.hit && block_is_machine(world_get_block(hit.block[0], hit.block[1], hit.block[2]));
}

// Holding the left button digs the block under the crosshair.
extern void edit_update(float dt) {
    if (menu.open != MENU_NONE) return;
    bool held = SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK;
    voxel_hit hit = aim();
    crosshair = dig_crosshair(&game, &hit, held);
    if (dig_step(&digging, &game, &hit, held, dt) == DIG_BROKE)
        chunk_rebuild_around(hit.block[0], hit.block[2]);
}

// Right click places the lamp in hand against the face under the crosshair, and does nothing with the tool.
// With the debug switch, middle click places stone.
extern void on_mouse_button(Uint8 button) {
    if (menu.open != MENU_NONE) return;
    voxel_hit hit = aim();
    bool placed = false;
    if (button == SDL_BUTTON_RIGHT && game.held == HELD_LAMP) placed = place_lamp(&game, &hit);
    else if (button == SDL_BUTTON_MIDDLE && debug_enabled()) placed = place_block(&hit, STONE);
    if (placed) chunk_rebuild_around(hit.block[0] + hit.normal[0], hit.block[2] + hit.normal[2]);
}
