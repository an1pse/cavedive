#include "vixx.h"

beacon_list placed_beacons;

extern int beacon_colour_at(int x, int y, int z) {
    for (size_t i = 0; i < placed_beacons.count; ++i) {
        const int *p = placed_beacons.items[i].pos;
        if (p[0] == x && p[1] == y && p[2] == z) return placed_beacons.items[i].colour;
    }
    return -1;
}

extern bool beacon_can_place(const game_state *g, const voxel_hit *hit) {
    int cell[3];
    return g->beacons > 0 && placed_beacons.count < BEACON_MAX && place_target(hit, cell);
}

extern bool beacon_place(game_state *g, const voxel_hit *hit) {
    int cell[3];
    if (!beacon_can_place(g, hit) || !place_target(hit, cell)) return false;
    bool used[BEACON_MAX] = {0};
    for (size_t i = 0; i < placed_beacons.count; ++i) used[placed_beacons.items[i].colour] = true;
    int colour = 0;
    while (used[colour]) ++colour; // one is free, as fewer than BEACON_MAX are placed
    placed_beacon b = { .pos = { cell[0], cell[1], cell[2] }, .colour = colour };
    nob_da_append(&placed_beacons, b);
    world_set_block(cell[0], cell[1], cell[2], BEACON);
    light_block_changed(cell[0], cell[1], cell[2]);
    if (--g->beacons == 0 && g->held == HELD_BEACON) game_select(g, HELD_TOOL);
    return true;
}

extern bool beacon_take(game_state *g, int x, int y, int z) {
    for (size_t i = 0; i < placed_beacons.count; ++i) {
        const int *p = placed_beacons.items[i].pos;
        if (p[0] != x || p[1] != y || p[2] != z) continue;
        placed_beacons.items[i] = placed_beacons.items[--placed_beacons.count];
        world_set_block(x, y, z, AIR);
        light_block_changed(x, y, z);
        ++g->beacons;
        return true;
    }
    return false;
}

extern bool beacons_consistent(void) {
    if (placed_beacons.count > BEACON_MAX) return false;
    unsigned seen = 0;
    for (size_t i = 0; i < placed_beacons.count; ++i) {
        const placed_beacon *b = &placed_beacons.items[i];
        if (b->colour < 0 || b->colour >= BEACON_MAX || (seen >> b->colour & 1)) return false;
        seen |= 1u << b->colour;
        if (world_get_block(b->pos[0], b->pos[1], b->pos[2]) != BEACON) return false;
    }
    size_t in_world = 0;
    for (int i = 0; i < GRID_AREA; ++i)
        for (int b = 0; b < CHUNK_VOLUME; ++b) in_world += wrld.chunks[i].blocks[b] == BEACON;
    return in_world == placed_beacons.count; // with distinct colours and a BEACON at each entry, no cell is listed twice
}
