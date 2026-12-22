// Distance and the way through open cells: who hears a noise, and which way a specter runs.
#include <limits.h>
#include <string.h>
#include "vixx.h"

#define FLOOD_POOL 8
#define SIDE (2 * FLOOD_RADIUS + 1)
#define GOAL_SNAP 2 // how far a goal where no body fits may move

struct flood {
    int goal[3];   // as asked for
    int lo[3];     // lowest corner of the cube around the source
    size_t edits;  // world_edits.count when filled
    uint64_t used; // when last asked for; 0: empty
    uint8_t dist[SIDE * SIDE * SIDE];
};

static struct flood pool[FLOOD_POOL];
static uint64_t asks;
static uint8_t *reached; // a byte a cell of the world, in LIGHT_INDEX order
static struct { uint32_t *items; size_t count, capacity; } open_cells;

static const int steps[6][3] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };

extern bool body_fits(int x, int y, int z) { return !world_blocks_player(x, y, z) && !world_blocks_player(x, y + 1, z); }

// The nearest cell to `at` where a body fits, the lower of two as near.
static bool nearest_fit(const int at[3], int out[3]) {
    for (int r = 0; r <= GOAL_SNAP * GOAL_SNAP; ++r)
        for (int dy = -GOAL_SNAP; dy <= GOAL_SNAP; ++dy)
            for (int dx = -GOAL_SNAP; dx <= GOAL_SNAP; ++dx)
                for (int dz = -GOAL_SNAP; dz <= GOAL_SNAP; ++dz) {
                    if (dx * dx + dy * dy + dz * dz != r || !body_fits(at[0] + dx, at[1] + dy, at[2] + dz)) continue;
                    out[0] = at[0] + dx; out[1] = at[1] + dy; out[2] = at[2] + dz;
                    return true;
                }
    return false;
}

// Where the cell is in f->dist; -1 outside the cube.
static int cube_index(const flood *f, int x, int y, int z) {
    x -= f->lo[0]; y -= f->lo[1]; z -= f->lo[2];
    if (x < 0 || y < 0 || z < 0 || x >= SIDE || y >= SIDE || z >= SIDE) return -1;
    return x + SIDE * (y + SIDE * z);
}

// Breadth first. No path of FLOOD_RADIUS steps leaves the cube.
static void fill(struct flood *f) {
    static int queue[SIDE * SIDE * SIDE][3];
    memset(f->dist, FLOOD_NONE, sizeof f->dist);
    f->edits = world_edits.count;
    int source[3] = { f->goal[0], f->goal[1], f->goal[2] };
    bool found = nearest_fit(f->goal, source);
    for (int a = 0; a < 3; ++a) f->lo[a] = source[a] - FLOOD_RADIUS;
    if (!found) return;
    memcpy(queue[0], source, sizeof source);
    f->dist[cube_index(f, source[0], source[1], source[2])] = 0;
    for (int head = 0, tail = 1; head < tail; ++head) {
        const int *at = queue[head];
        uint8_t d = f->dist[cube_index(f, at[0], at[1], at[2])];
        if (d == FLOOD_RADIUS) continue;
        for (int s = 0; s < 6; ++s) {
            int x = at[0] + steps[s][0], y = at[1] + steps[s][1], z = at[2] + steps[s][2];
            int i = cube_index(f, x, y, z);
            if (f->dist[i] != FLOOD_NONE || !body_fits(x, y, z)) continue;
            f->dist[i] = d + 1;
            queue[tail][0] = x; queue[tail][1] = y; queue[tail][2] = z;
            ++tail;
        }
    }
}

static struct flood *pooled(const int goal[3]) {
    for (int i = 0; i < FLOOD_POOL; ++i)
        if (pool[i].used && !memcmp(pool[i].goal, goal, sizeof pool[i].goal)) return &pool[i];
    return NULL;
}

extern bool flood_ready(const int goal[3]) {
    const struct flood *f = pooled(goal);
    return f && f->edits == world_edits.count;
}

extern const flood *flood_to(const int goal[3]) {
    struct flood *f = pooled(goal);
    bool stale = !f || f->edits != world_edits.count;
    if (!f) {
        f = &pool[0];
        for (int i = 1; i < FLOOD_POOL; ++i)
            if (pool[i].used < f->used) f = &pool[i];
        memcpy(f->goal, goal, sizeof f->goal);
    }
    if (stale) fill(f);
    f->used = ++asks;
    return f;
}

extern int flood_dist(const flood *f, int x, int y, int z) {
    int i = cube_index(f, x, y, z);
    return i < 0 ? FLOOD_NONE : f->dist[i];
}

extern bool flood_next(const flood *f, const int at[3], int out[3]) {
    int d = flood_dist(f, at[0], at[1], at[2]);
    if (d == 0 || d == FLOOD_NONE) return false;
    for (int s = 0; s < 6; ++s) {
        int x = at[0] + steps[s][0], y = at[1] + steps[s][1], z = at[2] + steps[s][2];
        if (flood_dist(f, x, y, z) != d - 1) continue;
        out[0] = x; out[1] = y; out[2] = z;
        return true;
    }
    return false;
}

#define CELLS ((size_t)WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS)
_Static_assert(CELLS <= UINT_MAX, "cell indices are 32 bits");

static void reach(int x, int y, int z) {
    if (!body_fits(x, y, z) || reached[LIGHT_INDEX(x, y, z)]) return; // body_fits first: it rejects cells outside the world
    reached[LIGHT_INDEX(x, y, z)] = 1;
    nob_da_append(&open_cells, LIGHT_INDEX(x, y, z));
}

extern void reach_fill(const int from[3]) {
    for (int i = 0; i < FLOOD_POOL; ++i) pool[i].used = 0;
    if (!reached) reached = arena_alloc(&permanent, CELLS, 1);
    memset(reached, 0, CELLS);
    open_cells.count = 0;
    int start[3];
    if (!nearest_fit(from, start)) return;
    reach(start[0], start[1], start[2]);
    for (size_t head = 0; head < open_cells.count; ++head) { // every reached cell stays listed, for reach_pick
        int c[3];
        cell_from_index(open_cells.items[head], c);
        for (int s = 0; s < 6; ++s) reach(c[0] + steps[s][0], c[1] + steps[s][1], c[2] + steps[s][2]);
    }
}

extern bool reach_has(int x, int y, int z) {
    return reached && body_fits(x, y, z) && reached[LIGHT_INDEX(x, y, z)];
}

extern bool reach_pick(uint32_t r, int out[3]) {
    if (!open_cells.count) return false;
    cell_from_index(open_cells.items[r % open_cells.count], out);
    return true;
}
