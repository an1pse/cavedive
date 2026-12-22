#include "gfx.h"
#include "sound.h"

static dig_state digging;
static crosshair_kind crosshair;
static dig_report report;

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
    combat_cancel_fight();
    digging = (dig_state){0};
    crosshair = CROSSHAIR_IDLE;
    report = (dig_report){0};
}

extern dig_report edit_dig_report(void) {
    return report;
}

extern crosshair_state edit_crosshair(void) {
    return (crosshair_state){ .kind = crosshair, .progress = report.fight ? combat.progress : digging.progress };
}

extern bool edit_aims_at_machine(void) {
    voxel_hit hit = world_raycast_solid(camera.position, camera.front, REACH);
    return hit.hit && block_is_machine(world_get_block(hit.block[0], hit.block[1], hit.block[2]));
}

// Holding the left button digs the block under the crosshair, or with the drill in hand fights the specter there, which comes
// before the block behind it. With a ladder or a beacon in hand, the crosshair says instead whether a click would place it,
// and leaves the digging to be seen in the world.
extern void edit_update(float dt) {
    if (menu.open != MENU_NONE) return;
    combat_step(&game, dt);
    bool held = SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK;
    const bool drill = game.held == HELD_TOOL;
    const bool hot = drill && held && combat.hot > 0; // as of before this frame's kill, which isn't refused
    const int aimed = drill ? specter_aimed(camera.position, camera.front, COMBAT_REACH, combat.target) : -1;
    vec3s fought = report.fought; // kept through a slip, when nothing is aimed at
    if (aimed >= 0) fought = glms_vec3_add(specters.items[aimed].position, (vec3s){ 0, SPECTER_HEIGHT / 2, 0 });
    const fight_result fight = drill_fight(&game, aimed, held, dt);
    if (fight == FIGHT_OVERHEATED) sound_overheated();
    const bool digs = held && !hot && !fight;

    voxel_hit hit = aim();
    if (game.held == HELD_LADDER) crosshair = plan_ladder().form == LADDER_NONE ? CROSSHAIR_BLOCKED : CROSSHAIR_IDLE;
    else if (game.held == HELD_BEACON) crosshair = beacon_can_place(&game, &hit) ? CROSSHAIR_IDLE : CROSSHAIR_BLOCKED;
    else crosshair = dig_crosshair(&game, &hit, held);
    const bool guarded = digs && hit.hit && specters_guard(hit.block[0], hit.block[1], hit.block[2]);
    if (guarded) crosshair = CROSSHAIR_BLOCKED; // a ladder or beacon in hand included
    if (fight) crosshair = CROSSHAIR_DIGGING;
    if (hot) crosshair = CROSSHAIR_BLOCKED;

    // Digging one cell of a ladder removes all of it, and its record.
    const ladder_record *found = hit.hit ? ladder_at(hit.block[0], hit.block[1], hit.block[2]) : NULL;
    const ladder_record ladder = found ? *found : (ladder_record){0};
    const block_type before = hit.hit ? world_get_block(hit.block[0], hit.block[1], hit.block[2]) : AIR;
    report = (dig_report){ .result = dig_step(&digging, &game, &hit, digs, dt), .tier = block_rock_tier(before), .button = held, .in_reach = hit.hit,
                           .refused = guarded || (drill && crosshair == CROSSHAIR_BLOCKED),
                           .fight = fight, .fought = fought,
                           .target = { hit.block[0], hit.block[1], hit.block[2] } };
    if (report.result != DIG_BROKE) return;
    sound_broke(hit.block, before);
    if (found) rebuild_ladder(&ladder);
    else chunk_rebuild_around(hit.block[0], hit.block[2]);
}

// Planned afresh at the click: ladder_place trusts the plan to fit the world as it is.
static void place_ladder_in_hand(void) {
    const ladder_plan plan = plan_ladder();
    if (!ladder_place(&game, &plan)) return;
    sound_placed(plan.start, plan.type, 0);
    rebuild_ladder(ladder_at(plan.start[0], plan.start[1], plan.start[2]));
}

// Right click places what is in hand, a lamp against the face under the crosshair, a ladder or a beacon, and does nothing
// with the tool. Once owned, the blade strikes instead at a specter, and swings at nothing with the tool in hand.
// With the debug switch, middle click places stone.
extern void on_mouse_button(Uint8 button) {
    if (menu.open != MENU_NONE) return;
    if (button == SDL_BUTTON_RIGHT && game.has_blade) {
        const int aimed = specter_aimed(camera.position, camera.front, COMBAT_REACH, 0);
        if (aimed >= 0 || game.held == HELD_TOOL) {
            const bool swings = combat.swing <= 0; // none starts while one is under way
            const int paid = blade_strike(&game, aimed);
            if (swings) sound_blade(paid >= 0);
            return;
        }
    }
    if (button == SDL_BUTTON_RIGHT && game.held == HELD_LADDER) {
        place_ladder_in_hand();
        return;
    }
    voxel_hit hit = aim();
    bool placed = false;
    block_type kind = STONE; // what was placed, for its sound
    if (button == SDL_BUTTON_RIGHT && game.held == HELD_LAMP) placed = place_lamp(&game, &hit), kind = LAMP;
    else if (button == SDL_BUTTON_RIGHT && game.held == HELD_BEACON) placed = beacon_place(&game, &hit), kind = BEACON;
    else if (button == SDL_BUTTON_MIDDLE && debug_enabled()) placed = place_block(&hit, STONE);
    if (!placed) return;
    int cell[3] = { hit.block[0] + hit.normal[0], hit.block[1] + hit.normal[1], hit.block[2] + hit.normal[2] };
    if (kind != STONE) sound_placed(cell, kind, kind == BEACON ? beacon_colour_at(cell[0], cell[1], cell[2]) : 0);
    chunk_rebuild_around(cell[0], cell[2]);
}
