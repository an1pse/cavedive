#include "vixx.h"

// What the look's pitch asks for, in degrees: below DOWN_PITCH a ladder down a drop, from there to ACROSS_PITCH a bridge.
#define DOWN_PITCH   -45.0f
#define ACROSS_PITCH  20.0f

#define REST_GAP 0.01f // feet this close to the top of a row of blocks rest on it; physics leaves a gap of 0.001

ladder_list placed_ladders;

extern void ladder_cell(const ladder_record *r, int i, int out[3]) {
    for (int a = 0; a < 3; ++a) out[a] = r->start[a];
    out[ladder_axis(r->type)] += i;
}

extern const ladder_record *ladder_at(int x, int y, int z) {
    const int cell[3] = { x, y, z };
    for (size_t i = 0; i < placed_ladders.count; ++i) {
        const ladder_record *r = &placed_ladders.items[i];
        int axis = ladder_axis(r->type), along = cell[axis] - r->start[axis];
        int b = (axis + 1) % 3, c = (axis + 2) % 3;
        if (along >= 0 && along < r->length && cell[b] == r->start[b] && cell[c] == r->start[c]) return r;
    }
    return NULL;
}

// --- Planning

// The wall ladder whose wall is one step along x or z, given as that step.
static block_type wall_ladder(int dx, int dz) {
    return dx > 0 ? LADDER_PX : dx < 0 ? LADDER_NX : dz > 0 ? LADDER_PZ : LADDER_NZ;
}

// Whether an air cell's lower neighbour, given here, carries a ladder of this type. Of a ladder standing there it is the top cell.
static bool supports(int x, int y, int z, block_type type) {
    return world_blocks_player(x, y, z) || world_get_block(x, y, z) == type;
}

// The height of the first cell with support under it, going down through air from y, that cell included. -1 if none is in reach.
static int find_bottom(int x, int y, int z, block_type type) {
    for (int i = 0; i < LADDER_MAX && world_free_at(x, y - i, z); ++i)
        if (supports(x, y - i - 1, z, type)) return y - i;
    return -1;
}

static ladder_plan plan_down(const voxel_hit *hit, const int ahead[3]) {
    if (!hit->hit || hit->normal[1] != 1) return (ladder_plan){0};
    int x = hit->block[0] + ahead[0], top = hit->block[1], z = hit->block[2] + ahead[2];
    if (!world_free_at(x, top, z) || !world_free_at(x, top - 1, z)) return (ladder_plan){0};
    block_type type = wall_ladder(-ahead[0], -ahead[2]);
    int bottom = find_bottom(x, top, z, type);
    if (bottom < 0) return (ladder_plan){0};
    return (ladder_plan){ LADDER_DOWN, type, { x, bottom, z }, top - bottom + 1 };
}

static ladder_plan plan_across(vec3s feet, const int ahead[3]) {
    const int axis = ahead[0] ? 0 : 2, sign = ahead[axis];
    int row = block_coord(feet.y - 0.5f);
    if (fabsf(feet.y - 0.5f - row) > REST_GAP) return (ladder_plan){0}; // in mid-air or on a wall ladder

    // The bridge starts right after the block that holds the player up. Leaning over the lip, that is the one behind.
    int cell[3] = { block_coord(feet.x), row, block_coord(feet.z) };
    if (!world_blocks_player(cell[0], cell[1], cell[2])) {
        bool reaches_back = sign * (feet.raw[axis] - cell[axis]) < PLAYER_HALF_WIDTH - 0.5f;
        cell[axis] -= sign;
        if (!reaches_back || !world_blocks_player(cell[0], cell[1], cell[2])) return (ladder_plan){0};
    }

    ladder_plan p = { .form = LADDER_ACROSS, .type = axis == 0 ? BRIDGE_X : BRIDGE_Z };
    for (cell[axis] += sign; p.length < LADDER_MAX && world_free_at(cell[0], cell[1], cell[2]); cell[axis] += sign) {
        if (player_overlaps_block(cell[0], cell[1], cell[2])) return (ladder_plan){0};
        // The record starts at the low end, whichever way the bridge was placed.
        if (p.length++ == 0 || sign < 0) for (int a = 0; a < 3; ++a) p.start[a] = cell[a];
    }
    bool lands = world_solid_at(cell[0], cell[1], cell[2]) && world_free_at(cell[0], cell[1] + 1, cell[2]);
    return p.length > 0 && lands ? p : (ladder_plan){0};
}

static ladder_plan plan_up(const voxel_hit *hit) {
    const int *wall = hit->block, *n = hit->normal;
    if (!hit->hit || (!n[0] && !n[2])) return (ladder_plan){0};
    int x = wall[0] + n[0], z = wall[2] + n[2];
    block_type type = wall_ladder(-n[0], -n[2]);
    int bottom = find_bottom(x, wall[1], z, type);
    if (bottom < 0) return (ladder_plan){0};
    int length = 0;
    while (length < LADDER_MAX && world_free_at(x, bottom + length, z) && world_solid_at(wall[0], bottom + length, wall[2])) ++length;
    return length ? (ladder_plan){ LADDER_UP, type, { x, bottom, z }, length } : (ladder_plan){0};
}

extern ladder_plan ladder_plan_for(vec3s eye, vec3s front, vec3s feet) {
    const voxel_hit hit = world_raycast_solid(eye, front, REACH);
    const float pitch = glm_deg(asinf(glm_clamp(front.y, -1.0f, 1.0f)));
    // One step along the horizontal axis closest to the look.
    int ahead[3] = { 0 };
    if (fabsf(front.x) >= fabsf(front.z)) ahead[0] = front.x < 0.0f ? -1 : 1;
    else ahead[2] = front.z < 0.0f ? -1 : 1;

    ladder_plan p = {0};
    if (pitch < DOWN_PITCH) p = plan_down(&hit, ahead);
    else if (pitch <= ACROSS_PITCH) p = plan_across(feet, ahead);
    return p.form != LADDER_NONE ? p : plan_up(&hit);
}

// --- Placing and taking

static void fill_cells(const ladder_record *r, block_type b) {
    for (int i = 0; i < r->length; ++i) {
        int c[3];
        ladder_cell(r, i, c);
        world_set_block(c[0], c[1], c[2], b);
        light_block_changed(c[0], c[1], c[2]);
    }
}

extern bool ladder_place(game_state *g, const ladder_plan *p) {
    if (g->ladders <= 0 || p->form == LADDER_NONE) return false;
    ladder_record r = { .start = { p->start[0], p->start[1], p->start[2] }, .type = p->type, .length = p->length };
    nob_da_append(&placed_ladders, r);
    fill_cells(&r, r.type);
    if (--g->ladders == 0 && g->held == HELD_LADDER) game_select(g, HELD_TOOL);
    return true;
}

extern bool ladder_take(game_state *g, int x, int y, int z) {
    const ladder_record *found = ladder_at(x, y, z);
    if (!found) return false;
    const ladder_record r = *found;
    placed_ladders.items[found - placed_ladders.items] = placed_ladders.items[placed_ladders.count - 1];
    --placed_ladders.count;
    fill_cells(&r, AIR);
    ++g->ladders;
    return true;
}

// A ladder is shorter than a chunk, so its two ends find every chunk: two along it at most, and as many beside them.
extern size_t ladder_affected_chunks(const ladder_record *r, vx_chunk *out[LADDER_MAX_CHUNKS]) {
    size_t n = 0;
    for (int end = 0; end < 2; ++end) {
        int c[3];
        ladder_cell(r, end * (r->length - 1), c);
        vx_chunk *around[3];
        const size_t found = world_affected_chunks(c[0], c[2], around);
        for (size_t i = 0; i < found; ++i) {
            size_t k = 0;
            while (k < n && out[k] != around[i]) ++k;
            if (k == n) out[n++] = around[i];
        }
    }
    return n;
}

extern bool ladders_consistent(void) {
    size_t recorded = 0, in_world = 0;
    for (size_t i = 0; i < placed_ladders.count; ++i) {
        const ladder_record *r = &placed_ladders.items[i];
        if (!block_is_ladder(r->type) || r->length < 1 || r->length > LADDER_MAX) return false;
        for (int k = 0; k < r->length; ++k) {
            int c[3];
            ladder_cell(r, k, c);
            // ladder_at finds the first record with the cell, so a cell in two records fails at the second.
            if (world_get_block(c[0], c[1], c[2]) != r->type || ladder_at(c[0], c[1], c[2]) != r) return false;
        }
        recorded += r->length;
    }
    for (int i = 0; i < GRID_AREA; ++i)
        for (int b = 0; b < CHUNK_VOLUME; ++b) in_world += block_is_ladder(wrld.chunks[i].blocks[b]);
    return recorded == in_world;
}
