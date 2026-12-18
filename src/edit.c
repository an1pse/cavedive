#include "gfx.h"

static dig_state digging;
static crosshair_kind crosshair;

static void rebuild(vx_chunk **chunks, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        chunk_mesh(chunks[i]);
        chunk_upload(chunks[i]);
    }
}

extern void chunk_rebuild_around(int x, int z) {
    vx_chunk *affected[3];
    rebuild(affected, world_affected_chunks(x, z, affected));
}

static void rebuild_ladder(const ladder_record *r) {
    vx_chunk *affected[LADDER_MAX_CHUNKS];
    rebuild(affected, ladder_affected_chunks(r, affected));
}

static voxel_hit aim(void) {
    return world_raycast(camera.position, camera.front, REACH);
}

static ladder_plan plan_ladder(void) {
    return ladder_plan_for(camera.position, camera.front, player.position);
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

// Holding the left button digs the block under the crosshair. With a ladder or a beacon in hand, the crosshair says instead
// whether a click would place it, and leaves the digging to be seen in the world.
extern void edit_update(float dt) {
    if (menu.open != MENU_NONE) return;
    bool held = SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK;
    voxel_hit hit = aim();
    if (game.held == HELD_LADDER) crosshair = plan_ladder().form == LADDER_NONE ? CROSSHAIR_BLOCKED : CROSSHAIR_IDLE;
    else if (game.held == HELD_BEACON) crosshair = beacon_can_place(&game, &hit) ? CROSSHAIR_IDLE : CROSSHAIR_BLOCKED;
    else crosshair = dig_crosshair(&game, &hit, held);

    // Digging one cell of a ladder removes all of it, and its record.
    const ladder_record *found = hit.hit ? ladder_at(hit.block[0], hit.block[1], hit.block[2]) : NULL;
    const ladder_record ladder = found ? *found : (ladder_record){0};
    if (dig_step(&digging, &game, &hit, held, dt) != DIG_BROKE) return;
    if (found) rebuild_ladder(&ladder);
    else chunk_rebuild_around(hit.block[0], hit.block[2]);
}

// Planned afresh at the click: ladder_place trusts the plan to fit the world as it is.
static void place_ladder_in_hand(void) {
    const ladder_plan plan = plan_ladder();
    if (ladder_place(&game, &plan)) rebuild_ladder(ladder_at(plan.start[0], plan.start[1], plan.start[2]));
}

// Right click places what is in hand, a lamp against the face under the crosshair, a ladder or a beacon, and does nothing
// with the tool.
// With the debug switch, middle click places stone.
extern void on_mouse_button(Uint8 button) {
    if (menu.open != MENU_NONE) return;
    if (button == SDL_BUTTON_RIGHT && game.held == HELD_LADDER) {
        place_ladder_in_hand();
        return;
    }
    voxel_hit hit = aim();
    bool placed = false;
    if (button == SDL_BUTTON_RIGHT && game.held == HELD_LAMP) placed = place_lamp(&game, &hit);
    else if (button == SDL_BUTTON_RIGHT && game.held == HELD_BEACON) placed = beacon_place(&game, &hit);
    else if (button == SDL_BUTTON_MIDDLE && debug_enabled()) placed = place_block(&hit, STONE);
    if (placed) chunk_rebuild_around(hit.block[0] + hit.normal[0], hit.block[2] + hit.normal[2]);
}
