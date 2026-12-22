#include <stdlib.h>
#include <string.h>
#include "vixx.h"

// Hardness is the seconds a block takes at tool speed 1.
static const float ROCK_HARDNESS[3] = { 1.0f, 2.0f, 3.5f }; // by rock tier, agate included
#define OBJECT_HARDNESS 0.2f // lamps, caches, ladders and beacons
#define UNDIGGABLE      -1.0f

#define CACHE_DROP_RADIUS 2 // a dropped cache lands in the 5x5x5 box around the spot

mineral_cache_list caches;

static void change_block(int x, int y, int z, block_type b) {
    world_set_block(x, y, z, b);
    light_block_changed(x, y, z);
}

extern int dig_required_tier(int x, int y, int z) {
    int tier = block_rock_tier(world_get_block(x, y, z));
    return tier < 0 ? 0 : tier;
}

extern float dig_hardness(int x, int y, int z) {
    block_type b = world_get_block(x, y, z);
    int tier = block_rock_tier(b);
    if (tier >= 0) return ROCK_HARDNESS[tier];
    return b == LAMP || b == CACHE || b == BEACON || block_is_ladder(b) ? OBJECT_HARDNESS : UNDIGGABLE;
}

static bool can_dig(const game_state *g, int x, int y, int z) {
    if (dig_hardness(x, y, z) < 0 || g->tool_tier < dig_required_tier(x, y, z) || specters_guard(x, y, z)) return false;
    block_type b = world_get_block(x, y, z);
    if (g->held != HELD_TOOL && b != LAMP && b != BEACON && !block_is_ladder(b)) return false; // an item in hand only picks those up
    return (!block_is_agate(b) && b != CACHE) || g->carried < game_capacity(g);
}

// Finishes digging a block: pays out what it holds and removes it. False if a cache still has units left.
static bool collect(game_state *g, int x, int y, int z) {
    block_type b = world_get_block(x, y, z);
    if (block_is_ladder(b)) return ladder_take(g, x, y, z);
    if (b == BEACON) return beacon_take(g, x, y, z);
    switch (b) {
    case CACHE:
        g->carried += cache_take(x, y, z, game_capacity(g) - g->carried);
        return world_get_block(x, y, z) != CACHE;
    case AGATE_SOFT: case AGATE_STONE: case AGATE_HARD: ++g->carried; break;
    case LAMP:  ++g->lamps; break;
    default: break;
    }
    change_block(x, y, z, AIR);
    return true;
}

extern dig_result dig_step(dig_state *d, game_state *g, const voxel_hit *hit, bool held, float dt) {
    int x = hit->block[0], y = hit->block[1], z = hit->block[2];
    if (!held || !hit->hit || !can_dig(g, x, y, z)) {
        *d = (dig_state){0};
        return DIG_NONE;
    }
    if (!d->active || d->target[0] != x || d->target[1] != y || d->target[2] != z)
        *d = (dig_state){ .target = { x, y, z }, .active = true };

    d->progress += game_tool_speed(g) * dt / dig_hardness(x, y, z);
    if (d->progress < 1.0f) return DIG_PROGRESS;

    d->progress = 0.0f;
    if (!collect(g, x, y, z)) return DIG_PROGRESS;
    d->active = false;
    return DIG_BROKE;
}

extern crosshair_kind dig_crosshair(const game_state *g, const voxel_hit *hit, bool held) {
    if (!held || !hit->hit) return CROSSHAIR_IDLE;
    if (specters_guard(hit->block[0], hit->block[1], hit->block[2])) return CROSSHAIR_BLOCKED; // whatever is in hand
    if (can_dig(g, hit->block[0], hit->block[1], hit->block[2])) return CROSSHAIR_DIGGING;
    return g->held == HELD_TOOL ? CROSSHAIR_BLOCKED : CROSSHAIR_IDLE; // red means the tool in hand fails
}

extern bool place_target(const voxel_hit *hit, int out[3]) {
    const int *n = hit->normal;
    if (!hit->hit || (!n[0] && !n[1] && !n[2])) return false;
    // On a ladder, the look meets it from inside its cell, and the cell in front of that face is behind the player.
    const int *at = hit->block;
    if (block_is_ladder(world_get_block(at[0], at[1], at[2])) && player_overlaps_block(at[0], at[1], at[2])) return false;
    int x = at[0] + n[0], y = at[1] + n[1], z = at[2] + n[2];
    if (!world_free_at(x, y, z) || player_overlaps_block(x, y, z)) return false;
    out[0] = x; out[1] = y; out[2] = z;
    return true;
}

extern bool place_block(const voxel_hit *hit, block_type b) {
    int cell[3];
    if (!place_target(hit, cell)) return false;
    change_block(cell[0], cell[1], cell[2], b);
    return true;
}

extern bool place_lamp(game_state *g, const voxel_hit *hit) {
    if (g->lamps <= 0 || !place_block(hit, LAMP)) return false;
    if (--g->lamps == 0) g->held = HELD_TOOL;
    return true;
}

extern bool spawn_floor_mend(int out[3]) {
    ivec3s feet = block_containing(world_spawn_point());
    int x = feet.x, y = feet.y - 1, z = feet.z;
    if (!world_free_at(x, y, z)) return false;
    change_block(x, y, z, SOFT);
    out[0] = x; out[1] = y; out[2] = z;
    return true;
}

extern bool cache_drop(int x, int y, int z, int units, int out[3]) {
    if (units <= 0) return false;
    const int r = CACHE_DROP_RADIUS;
    for (int dist = 0; dist <= 3 * r; ++dist)
        for (int dy = -r; dy <= r; ++dy)
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx) {
                    if (abs(dx) + abs(dy) + abs(dz) != dist || !world_free_at(x + dx, y + dy, z + dz)) continue;
                    mineral_cache c = { .pos = { x + dx, y + dy, z + dz }, .units = units,
                                        .specters = game.specters_left ? stake_bonus(game.stake) : 0 };
                    da_append(&caches, c);
                    change_block(c.pos[0], c.pos[1], c.pos[2], CACHE);
                    for (int i = 0; i < 3; ++i) out[i] = c.pos[i];
                    return true;
                }
    return false;
}

extern mineral_cache *cache_at(const int at[3]) {
    for (size_t i = 0; i < caches.count; ++i)
        if (!memcmp(caches.items[i].pos, at, sizeof caches.items[i].pos)) return &caches.items[i];
    return NULL;
}

extern int cache_take(int x, int y, int z, int max_units) {
    if (max_units <= 0) return 0;
    mineral_cache *c = cache_at((int[3]){ x, y, z });
    if (!c) return 0;
    int taken = c->units < max_units ? c->units : max_units;
    c->units -= taken;
    if (!c->units) {
        *c = caches.items[--caches.count];
        change_block(x, y, z, AIR);
    }
    return taken;
}

extern int loss_settle(game_state *g, const int fell[3], int changed[2][3]) {
    int n = 0, units = game_apply_loss(g);
    if (spawn_floor_mend(changed[n])) ++n; // before the drop, so that a cache can't take the place of the missing floor
    if (cache_drop(fell[0], fell[1], fell[2], units, changed[n])) ++n;
    else g->carried = units; // no room for a cache: the player keeps the mineral
    return n;
}
