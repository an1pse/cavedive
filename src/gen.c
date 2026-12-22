#define STB_PERLIN_IMPLEMENTATION
#include "stb_perlin.h"
#include <math.h>
#include "vixx.h"

// Hardness tiers, by height plus noise. NOISE <= 6 keeps y >= 49 soft and y <= 14 hard.
#define TIER_SCALE    0.05f
#define TIER_NOISE    6.0f
#define SOFT_ABOVE    42.0f
#define STONE_ABOVE   21.0f

// Caves are air where two noise fields are both near zero, which traces winding tubes.
#define WORM_SCALE_XZ 0.045f
#define WORM_SCALE_Y  0.09f
#define WORM_BAND     0.13f

// Agate balls per chunk and their largest radius, by tier. The smallest radius is 1.
static const int   agate_clusters[3]   = { 20, 26, 36 };
static const float agate_max_radius[3] = { 2.0f, 2.5f, 3.0f };

// The machine room's air, inclusive. Its floor is the layer below.
static const int room_min[3] = { 250, 45, 250 };
static const int room_max[3] = { 262, 49, 262 };
#define ROOM_SOFT_MARGIN 4

static const int machine_origin[3] = { 255, 45, 250 };
static const int machine_light[3]  = { 256, 46, 253 };
static const int room_light_at[3]  = { 252, 256, 260 }; // x and z of the ceiling lights, three by three
#define MACHINE_SIZE 3

#define TUNNEL_STEPS    150
#define TUNNEL_STRAIGHT 4     // first steps, straight out through the wall
#define TUNNEL_RADIUS   1.5f
#define TUNNEL_TURN     0.35f // most the heading changes per step, in radians
#define TUNNEL_MAX_TURN 1.05f // most it strays from straight out
#define TUNNEL_TILT     0.05f // most the slope changes per step
#define TUNNEL_MAX_TILT 0.2f  // steepest slope; keeps floor steps walkable
#define TUNNEL_LOWEST   24.0f // limits for the tunnel's centre
#define TUNNEL_HIGHEST  58.0f

static uint32_t rng_next(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *state = x;
}

static uint32_t rng_start(uint32_t seed) {
    // Spreads neighbouring seeds apart; xorshift can't leave zero.
    uint32_t x = (seed ^ (seed >> 16)) * 0x45D9F3Bu + 0x9E3779B9u;
    x ^= x >> 16;
    return x ? x : 1;
}

static int rng_below(uint32_t *state, int n) { return (int)(rng_next(state) % (uint32_t)n); }

static float rng_range(uint32_t *state, float lo, float hi) {
    return lo + (hi - lo) * (float)(rng_next(state) >> 8) / (float)(1 << 24);
}

typedef struct {
    vec3s tier, worm_a, worm_b;
} noise_offsets;

// Where each noise field is sampled. Perlin noise repeats every 256 cells and is zero at every
// lattice point, so worm_b sits half a cell off worm_a: lined-up lattices would make a grid of holes.
static noise_offsets offsets_for(uint32_t seed) {
    noise_offsets o;
    uint32_t rng = rng_start(seed);
    for (int i = 0; i < 3; ++i) {
        o.tier.raw[i]   = rng_below(&rng, 128);
        o.worm_a.raw[i] = rng_below(&rng, 128);
        o.worm_b.raw[i] = rng_below(&rng, 128) + 0.5f;
    }
    return o;
}

static float noise_at(vec3s offset, float x, float y, float z) {
    return stb_perlin_noise3(x + offset.x, y + offset.y, z + offset.z, 0, 0, 0);
}

static bool near_room(int x, int y, int z) {
    const int p[3] = { x, y, z };
    for (int i = 0; i < 3; ++i)
        if (p[i] < room_min[i] - ROOM_SOFT_MARGIN || p[i] > room_max[i] + ROOM_SOFT_MARGIN) return false;
    return true;
}

static int tier_at(const noise_offsets *o, int x, int y, int z) {
    if (near_room(x, y, z)) return 0;
    float v = y + TIER_NOISE * noise_at(o->tier, x * TIER_SCALE, y * TIER_SCALE, z * TIER_SCALE);
    return v >= SOFT_ABOVE ? 0 : v >= STONE_ABOVE ? 1 : 2;
}

// Hardness of the rock at a position: 0 soft, 1 stone, 2 hard. Depends only on wrld.seed, not on the blocks.
extern int gen_tier_at(int x, int y, int z) {
    noise_offsets o = offsets_for(wrld.seed);
    return tier_at(&o, x, y, z);
}

static bool worm_at(const noise_offsets *o, int x, int y, int z) {
    float sx = x * WORM_SCALE_XZ, sy = y * WORM_SCALE_Y, sz = z * WORM_SCALE_XZ;
    return fabsf(noise_at(o->worm_a, sx, sy, sz)) < WORM_BAND
        && fabsf(noise_at(o->worm_b, sx, sy, sz)) < WORM_BAND;
}

static void fill_chunk(vx_chunk *chunk, const noise_offsets *o) {
    int ox = (int)chunk->chunk_pos.x, oz = (int)chunk->chunk_pos.z;
    for (int z = 0; z < CHUNK_SIZE; ++z)
        for (int y = 0; y < CHUNK_SIZE; ++y)
            for (int x = 0; x < CHUNK_SIZE; ++x)
                chunk->blocks[BLOCK_INDEX(x, y, z)] = worm_at(o, ox + x, y, oz + z)
                    ? AIR : SOFT + tier_at(o, ox + x, y, oz + z);
}

static bool is_rock(block_type b) { return b == SOFT || b == STONE || b == HARD; }

// Turns the rock in a ball into agate, each block into the kind for the rock it replaces.
static void agate_ball(const int c[3], float radius) {
    int r = (int)radius;
    for (int dz = -r; dz <= r; ++dz)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if (dx*dx + dy*dy + dz*dz <= radius * radius) {
                    int x = c[0] + dx, y = c[1] + dy, z = c[2] + dz;
                    block_type agate = agate_for_rock(world_get_block(x, y, z));
                    if (agate != AIR) world_write_block(x, y, z, agate);
                }
}

static void place_agate(const vx_chunk *chunk, const noise_offsets *o, uint32_t *rng) {
    int left[3] = { agate_clusters[0], agate_clusters[1], agate_clusters[2] };
    // Every column holds all three tiers, so this ends.
    while (left[0] + left[1] + left[2] > 0) {
        int c[3] = {
            (int)chunk->chunk_pos.x + rng_below(rng, CHUNK_SIZE),
            rng_below(rng, CHUNK_SIZE),
            (int)chunk->chunk_pos.z + rng_below(rng, CHUNK_SIZE),
        };
        int tier = tier_at(o, c[0], c[1], c[2]);
        if (!left[tier] || !is_rock(world_get_block(c[0], c[1], c[2]))) continue;
        --left[tier];
        agate_ball(c, rng_range(rng, 1.0f, agate_max_radius[tier]));
    }
}

static void seal_edges(void) {
    for (int a = 0; a < WORLD_BLOCKS; ++a) {
        for (int b = 0; b < WORLD_BLOCKS; ++b) {
            world_write_block(a, 0, b, BOUNDARY);
            world_write_block(a, CHUNK_SIZE - 1, b, BOUNDARY);
        }
        for (int y = 0; y < CHUNK_SIZE; ++y) {
            world_write_block(a, y, 0, BOUNDARY);
            world_write_block(a, y, WORLD_BLOCKS - 1, BOUNDARY);
            world_write_block(0, y, a, BOUNDARY);
            world_write_block(WORLD_BLOCKS - 1, y, a, BOUNDARY);
        }
    }
}

static void carve_room(void) {
    for (int z = room_min[2]; z <= room_max[2]; ++z)
        for (int x = room_min[0]; x <= room_max[0]; ++x) {
            world_write_block(x, room_min[1] - 1, z, SOFT);
            for (int y = room_min[1]; y <= room_max[1]; ++y) world_write_block(x, y, z, AIR);
        }
}

// The front face looks toward +z: a screen over a row of keys between two panels.
static block_type machine_block(int dx, int dy, int dz) {
    if (dz < MACHINE_SIZE - 1) return MACHINE_BODY;
    if (dy > 0) return MACHINE_SCREEN;
    return dx == 1 ? MACHINE_KEYS : MACHINE_PANEL;
}

static void place_machine(void) {
    for (int dz = 0; dz < MACHINE_SIZE; ++dz)
        for (int dy = 0; dy < MACHINE_SIZE; ++dy)
            for (int dx = 0; dx < MACHINE_SIZE; ++dx)
                world_write_block(machine_origin[0] + dx, machine_origin[1] + dy, machine_origin[2] + dz,
                        machine_block(dx, dy, dz));
    for (int i = 0; i < 3; ++i) {
        wrld.machine_origin[i] = machine_origin[i];
        wrld.machine_light[i]  = machine_light[i];
        wrld.room_min[i]       = room_min[i];
        wrld.room_max[i]       = room_max[i];
    }
    for (int i = 0; i < ROOM_LIGHTS; ++i) {
        wrld.room_lights[i][0] = room_light_at[i % 3];
        wrld.room_lights[i][1] = room_max[1];
        wrld.room_lights[i][2] = room_light_at[i / 3];
    }
    wrld.has_machine = true;
}

static void carve_tunnel_cell(int x, int y, int z) {
    bool room_floor = y == room_min[1] - 1 && x >= room_min[0] && x <= room_max[0]
                                           && z >= room_min[2] && z <= room_max[2];
    if (!room_floor && !block_is_machine(world_get_block(x, y, z))) world_write_block(x, y, z, AIR);
}

// A walkable random walk. Its heading stays within about 60 degrees of `yaw`, so it leads away
// from the room, and too few steps to reach the world's edge keep it off the boundary.
static void carve_tunnel(vec3s p, float yaw, uint32_t *rng) {
    float turn = 0.0f, pitch = 0.0f;
    for (int step = 0; step < TUNNEL_STEPS; ++step) {
        int c[3];
        for (int i = 0; i < 3; ++i) c[i] = block_coord(p.raw[i]);
        for (int z = c[2] - 2; z <= c[2] + 2; ++z)
            for (int y = c[1] - 2; y <= c[1] + 2; ++y)
                for (int x = c[0] - 2; x <= c[0] + 2; ++x)
                    if (glms_vec3_distance(p, (vec3s){ x, y, z }) <= TUNNEL_RADIUS) carve_tunnel_cell(x, y, z);

        if (step >= TUNNEL_STRAIGHT) {
            turn  = glm_clamp(turn  + rng_range(rng, -TUNNEL_TURN, TUNNEL_TURN), -TUNNEL_MAX_TURN, TUNNEL_MAX_TURN);
            pitch = glm_clamp(pitch + rng_range(rng, -TUNNEL_TILT, TUNNEL_TILT), -TUNNEL_MAX_TILT, TUNNEL_MAX_TILT);
        }
        p.x += cosf(yaw + turn) * cosf(pitch);
        p.z += sinf(yaw + turn) * cosf(pitch);
        p.y = glm_clamp(p.y + sinf(pitch), TUNNEL_LOWEST, TUNNEL_HIGHEST);
    }
}

static void carve_tunnels(uint32_t *rng) {
    carve_tunnel((vec3s){ room_max[0], 46, 256 }, 0.0f, rng);
    carve_tunnel((vec3s){ 256, 46, room_max[2] }, GLM_PI_2f, rng);
    carve_tunnel((vec3s){ room_min[0], 46, 256 }, GLM_PIf, rng);
    carve_tunnel((vec3s){ 260, 46, room_min[2] }, -GLM_PI_2f, rng); // beside the machine
}

extern bool gen_pinned(int x, int y, int z) {
    const int *m = machine_origin;
    return x <= 0 || y <= 0 || z <= 0 || x >= WORLD_BLOCKS - 1 || y >= CHUNK_SIZE - 1 || z >= WORLD_BLOCKS - 1
        || (x >= m[0] && y >= m[1] && z >= m[2]
            && x < m[0] + MACHINE_SIZE && y < m[1] + MACHINE_SIZE && z < m[2] + MACHINE_SIZE);
}

// Rebuilds every block from the seed and forgets all edits. Chunks keep their GL buffers.
extern void world_generate(uint32_t seed) {
    world_init_chunks();
    world_edits.count = 0;
    wrld.seed = seed;
    noise_offsets o = offsets_for(seed);
    uint32_t rng = rng_start(~seed);

    for (int i = 0; i < GRID_AREA; ++i) fill_chunk(&wrld.chunks[i], &o);
    for (int i = 0; i < GRID_AREA; ++i) place_agate(&wrld.chunks[i], &o, &rng);
    seal_edges();
    carve_room();
    place_machine();
    carve_tunnels(&rng);
}

// Feet position in the machine room, with the eye just inside claimed light and the machine within reach.
// The default camera yaw faces the machine from here.
extern vec3s world_spawn_point(void) {
    return (vec3s){ 256.0f, 44.501f, 256.0f };
}
