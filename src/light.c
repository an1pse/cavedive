#include <math.h>
#include <string.h>
#include "vixx.h"

#define MAX_LEVEL 15
// A changed cell holds at most MAX_LEVEL, so nothing further than this from it can change.
#define RELIGHT_RADIUS 15
#define LIGHT_VOLUME (WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS)

// Warm light wavers as the sum of two sine waves. Speeds are in radians per second.
#define FLICKER_SLOW_AMOUNT 0.025f
#define FLICKER_SLOW_SPEED  10.3f
#define FLICKER_FAST_AMOUNT 0.02f
#define FLICKER_FAST_SPEED  23.7f
#define FLICKER_FAST_PHASE  1.3f

typedef struct { int lo[3], hi[3]; } light_box; // inclusive; empty if any lo > hi

static const int world_max[3] = { WORLD_BLOCKS - 1, CHUNK_SIZE - 1, WORLD_BLOCKS - 1 };

static uint8_t *grids[LIGHT_CHANNELS];
static struct { int pos[3]; uint8_t level; } player_light;
static light_box dirty;
static bool has_dirty;

// Cells waiting to spread, by light level. Spreading the brightest first settles each cell once.
static struct { uint32_t *items; size_t count, capacity; } pending[MAX_LEVEL + 1];

static light_box whole_world(void) {
    light_box b = {0};
    memcpy(b.hi, world_max, sizeof b.hi);
    return b;
}

static light_box box_around(const int c[3]) {
    light_box b;
    for (int i = 0; i < 3; ++i) {
        b.lo[i] = c[i] - RELIGHT_RADIUS > 0 ? c[i] - RELIGHT_RADIUS : 0;
        b.hi[i] = c[i] + RELIGHT_RADIUS < world_max[i] ? c[i] + RELIGHT_RADIUS : world_max[i];
    }
    return b;
}

static bool box_holds(const light_box *b, const int c[3]) {
    for (int i = 0; i < 3; ++i)
        if (c[i] < b->lo[i] || c[i] > b->hi[i]) return false;
    return true;
}

static bool box_empty(const light_box *b) {
    return b->lo[0] > b->hi[0] || b->lo[1] > b->hi[1] || b->lo[2] > b->hi[2];
}

static void mark_dirty(const light_box *b) {
    if (!has_dirty) { dirty = *b; has_dirty = true; return; }
    for (int i = 0; i < 3; ++i) {
        if (b->lo[i] < dirty.lo[i]) dirty.lo[i] = b->lo[i];
        if (b->hi[i] > dirty.hi[i]) dirty.hi[i] = b->hi[i];
    }
}

// Lights a non-solid cell if that makes it brighter, and queues it to spread.
static void raise_light(uint8_t *grid, int x, int y, int z, uint8_t level) {
    if (world_solid_at(x, y, z)) return;
    uint32_t i = LIGHT_INDEX(x, y, z);
    if (grid[i] >= level) return;
    grid[i] = level;
    nob_da_append(&pending[level], i);
}

static void spread(uint8_t *grid) {
    for (int level = MAX_LEVEL; level > 0; --level) {
        for (size_t n = 0; level > 1 && n < pending[level].count; ++n) {
            uint32_t i = pending[level].items[n];
            if (grid[i] != level) continue; // raised again since it was queued
            int c[3];
            cell_from_index(i, c);
            int x = c[0], y = c[1], z = c[2];
            raise_light(grid, x - 1, y, z, level - 1);
            raise_light(grid, x + 1, y, z, level - 1);
            raise_light(grid, x, y - 1, z, level - 1);
            raise_light(grid, x, y + 1, z, level - 1);
            raise_light(grid, x, y, z - 1, level - 1);
            raise_light(grid, x, y, z + 1, level - 1);
        }
        pending[level].count = 0;
    }
}

static void emit(light_channel ch, const light_box *b) {
    uint8_t *grid = grids[ch];
    switch (ch) {
    case LIGHT_FIXED:
        for (int z = b->lo[2]; z <= b->hi[2]; ++z)
            for (int y = b->lo[1]; y <= b->hi[1]; ++y)
                for (int x = b->lo[0]; x <= b->hi[0]; ++x)
                    if (world_get_block(x, y, z) == LAMP) raise_light(grid, x, y, z, LAMP_LEVEL);
        for (int i = 0; wrld.has_machine && i < ROOM_LIGHTS; ++i) {
            const int *c = wrld.room_lights[i];
            if (box_holds(b, c)) raise_light(grid, c[0], c[1], c[2], ROOM_LIGHT_LEVEL);
        }
        break;
    case LIGHT_GREEN: {
        const int *m = wrld.machine_light;
        if (wrld.has_machine && box_holds(b, m)) raise_light(grid, m[0], m[1], m[2], MACHINE_LEVEL);
        break;
    }
    case LIGHT_PLAYER: {
        const int *p = player_light.pos;
        if (player_light.level && box_holds(b, p)) raise_light(grid, p[0], p[1], p[2], player_light.level);
        break;
    }
    default: break;
    }
}

// Queues the lit cells just outside the box, so light from beyond it flows back in.
static void queue_border(const uint8_t *grid, const light_box *b) {
    for (int a = 0; a < 3; ++a) {
        int u = (a + 1) % 3, v = (a + 2) % 3;
        for (int side = 0; side < 2; ++side) {
            int c[3];
            c[a] = side ? b->hi[a] + 1 : b->lo[a] - 1;
            if (c[a] < 0 || c[a] > world_max[a]) continue;
            for (c[u] = b->lo[u]; c[u] <= b->hi[u]; ++c[u])
                for (c[v] = b->lo[v]; c[v] <= b->hi[v]; ++c[v]) {
                    uint32_t i = LIGHT_INDEX(c[0], c[1], c[2]);
                    if (grid[i]) nob_da_append(&pending[grid[i]], i);
                }
        }
    }
}

// Recomputes one channel inside the box. Light outside the box must already be right.
static void relight(light_channel ch, const light_box *b) {
    if (box_empty(b)) return;
    for (int z = b->lo[2]; z <= b->hi[2]; ++z)
        for (int y = b->lo[1]; y <= b->hi[1]; ++y)
            memset(&grids[ch][LIGHT_INDEX(b->lo[0], y, z)], 0, b->hi[0] - b->lo[0] + 1);
    queue_border(grids[ch], b);
    emit(ch, b);
    spread(grids[ch]);
    mark_dirty(b);
}

extern void light_init(void) {
    for (int ch = 0; ch < LIGHT_CHANNELS; ++ch) {
        if (grids[ch]) memset(grids[ch], 0, LIGHT_VOLUME);
        else grids[ch] = arena_alloc_zeroed(&permanent, LIGHT_VOLUME, 1);
    }
    player_light.level = 0;
    light_box all = whole_world();
    mark_dirty(&all);
}

extern void light_rebuild_all(void) {
    light_box all = whole_world();
    for (int ch = 0; ch < LIGHT_CHANNELS; ++ch) relight(ch, &all);
}

extern void light_block_changed(int x, int y, int z) {
    light_box b = box_around((int[3]){ x, y, z });
    for (int ch = 0; ch < LIGHT_CHANNELS; ++ch) relight(ch, &b);
}

extern void light_set_player(int x, int y, int z, uint8_t level) {
    if (level > MAX_LEVEL) level = MAX_LEVEL;
    const int *p = player_light.pos;
    if (level == player_light.level && (!level || (x == p[0] && y == p[1] && z == p[2]))) return;

    if (player_light.level) {
        light_box old = box_around(p);
        player_light.level = 0;
        relight(LIGHT_PLAYER, &old);
    }
    if (level) {
        player_light.pos[0] = x; player_light.pos[1] = y; player_light.pos[2] = z;
        player_light.level = level;
        light_box new = box_around(p);
        relight(LIGHT_PLAYER, &new);
    }
}

extern uint8_t light_get(light_channel ch, int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0 || x > world_max[0] || y > world_max[1] || z > world_max[2]) return 0;
    return grids[ch][LIGHT_INDEX(x, y, z)];
}

extern uint8_t light_claimed(int x, int y, int z) {
    uint8_t fixed = light_get(LIGHT_FIXED, x, y, z), green = light_get(LIGHT_GREEN, x, y, z);
    return fixed > green ? fixed : green;
}

extern bool territory_claimed(int x, int y, int z) {
    return world_in_room(x, y, z) || light_claimed(x, y, z) >= CLAIM_LEVEL;
}

extern bool light_take_dirty(int lo[3], int hi[3]) {
    if (!has_dirty) return false;
    memcpy(lo, dirty.lo, sizeof dirty.lo);
    memcpy(hi, dirty.hi, sizeof dirty.hi);
    has_dirty = false;
    return true;
}

// Takes game time, not wall clock, so captures are repeatable.
extern float light_flicker(float game_time) {
    return 1.0f + FLICKER_SLOW_AMOUNT * sinf(game_time * FLICKER_SLOW_SPEED)
                + FLICKER_FAST_AMOUNT * sinf(game_time * FLICKER_FAST_SPEED + FLICKER_FAST_PHASE);
}

// brightness() and the sum in light_tint_at are the voxel fragment shader's, so change them together.
static float brightness(uint8_t level) {
    const float darkest = powf(FALLOFF, MAX_LEVEL);
    return fmaxf((powf(FALLOFF, MAX_LEVEL - level) - darkest) / (1.0f - darkest), 0.0f);
}

extern vec3s light_tint_at(int x, int y, int z, float flicker) {
    uint8_t fixed = light_get(LIGHT_FIXED, x, y, z), player = light_get(LIGHT_PLAYER, x, y, z);
    float b = brightness(fixed > player ? fixed : player) * flicker, warm = b * WARM_STRENGTH;
    float green = brightness(light_get(LIGHT_GREEN, x, y, z));
    return (vec3s){ warm + GREEN_LIGHT_R * green + AMBIENT_R,
                    (WARM_GREEN_DIM + WARM_GREEN_RISE * b * b) * warm + GREEN_LIGHT_G * green + AMBIENT_G,
                    (WARM_BLUE_DIM + WARM_BLUE_RISE * b * b) * warm + GREEN_LIGHT_B * green + AMBIENT_B };
}
