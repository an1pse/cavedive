#include <string.h>
#include "probe.h"

#define SOLID_AT(x, y, z) block_solid(world_get_block(x, y, z))

static bool is_edge(int x, int y, int z) {
    return x == 0 || z == 0 || y == 0 || x == WORLD_BLOCKS-1 || z == WORLD_BLOCKS-1 || y == CHUNK_SIZE-1;
}

static bool touches_air(int x, int y, int z) {
    return world_get_block(x + 1, y, z) == AIR || world_get_block(x - 1, y, z) == AIR
        || world_get_block(x, y + 1, z) == AIR || world_get_block(x, y - 1, z) == AIR
        || world_get_block(x, y, z + 1) == AIR || world_get_block(x, y, z - 1) == AIR;
}

static int outside(int v, int lo, int hi) { return v < lo ? lo - v : v > hi ? v - hi : 0; }

// Agate the starting shovel can dig, visible from open air, by distance from the room's walls.
// The first upgrade costs 40 units, so enough of it has to be close by.
static void check_starting_agate(void) {
    int near32 = 0, near64 = 0;
    for (int z = 250 - 64; z <= 262 + 64; ++z) for (int y = 1; y < CHUNK_SIZE-1; ++y) for (int x = 250 - 64; x <= 262 + 64; ++x) {
        if (world_get_block(x, y, z) != AGATE_SOFT || !touches_air(x, y, z)) continue;
        int dx = outside(x, 250, 262), dy = outside(y, 45, 49), dz = outside(z, 250, 262);
        int d2 = dx*dx + dy*dy + dz*dz;
        near32 += d2 <= 32*32;
        near64 += d2 <= 64*64;
    }
    printf("exposed soft-tier agate: %d within 32 blocks, %d within 64\n", near32, near64);
    CHECK(near32 >= 20);
    CHECK(near64 >= 60);
}

static void check_blocks(void) {
    long rock[3] = {0}, agate[3] = {0};
    long air = 0, inner = 0, agate_top = 0, agate_bottom = 0, bad_edge = 0, bad_rock = 0, bad_agate = 0, machine = 0;
    for (int z = 0; z < WORLD_BLOCKS; ++z) for (int y = 0; y < CHUNK_SIZE; ++y) for (int x = 0; x < WORLD_BLOCKS; ++x) {
        block_type b = world_get_block(x, y, z);
        if (is_edge(x, y, z)) { bad_edge += b != BOUNDARY; continue; }
        ++inner;
        if (b == AIR) ++air;
        else if (block_is_agate(b)) {
            int tier = gen_tier_at(x, y, z);
            ++agate[tier];
            bad_agate += block_rock_tier(b) != tier;
            if (y >= 43) ++agate_top;
            if (y < 21) ++agate_bottom;
        }
        else if (block_is_machine(b)) ++machine;
        else {
            int tier = gen_tier_at(x, y, z);
            ++rock[tier];
            bad_rock += b != SOFT + tier;
        }
    }
    double f = (double)air / inner;
    printf("air %.4f, agate y>=43: %ld, y<21: %ld\n", f, agate_top, agate_bottom);
    double share[3];
    for (int i = 0; i < 3; ++i) share[i] = (double)agate[i] / (agate[i] + rock[i]);
    printf("agate share of rock: soft %.4f, stone %.4f, hard %.4f\n", share[0], share[1], share[2]);
    CHECK(share[1] > 1.5 * share[0]); CHECK(share[2] > 1.5 * share[1]); // a richer find in harder rock
    CHECK(share[2] < 0.03);
    CHECK_INT(bad_edge, 0);
    CHECK_INT(bad_rock, 0);                          // the fill agrees with gen_tier_at
    CHECK_INT(bad_agate, 0);                         // and so does the kind of every agate block
    CHECK(agate[0] > 0 && agate[1] > 0 && agate[2] > 0);
    CHECK_INT(machine, 27);
    CHECK(f > 0.08 && f < 0.25);                     // mostly rock
    CHECK(agate_bottom > agate_top);                 // richer lower
    CHECK(agate_top > 0);
}

static void check_tiers(void) {
    for (int i = 0; i < 200; ++i) {
        CHECK_INT(gen_tier_at(17*i % 500 + 5, 60, 31*i % 500 + 5), 0);
        CHECK_INT(gen_tier_at(17*i % 500 + 5, 5, 31*i % 500 + 5), 2);
    }
    // Soft rock within 4 blocks of the room, so the starting shovel works there.
    long hard_near_room = 0;
    for (int z = 246; z <= 266; ++z) for (int y = 41; y <= 53; ++y) for (int x = 246; x <= 266; ++x)
        hard_near_room += gen_tier_at(x, y, z) != 0;
    CHECK_INT(hard_near_room, 0);
}

static void check_room(void) {
    CHECK(wrld.has_machine);
    CHECK_INT(wrld.machine_origin[0], 255); CHECK_INT(wrld.machine_origin[1], 45); CHECK_INT(wrld.machine_origin[2], 250);
    CHECK_INT(wrld.machine_light[0], 256); CHECK_INT(wrld.machine_light[1], 46); CHECK_INT(wrld.machine_light[2], 253);

    for (int z = 250; z <= 262; ++z) for (int x = 250; x <= 262; ++x) {
        CHECK_INT(world_get_block(x, 44, z), SOFT);
        for (int y = 45; y <= 49; ++y) {
            block_type want = AIR;
            if (x >= 255 && x <= 257 && y <= 47 && z <= 252) {
                if (z < 252)       want = MACHINE_BODY;
                else if (y >= 46)  want = MACHINE_SCREEN;
                else if (x == 256) want = MACHINE_KEYS;
                else               want = MACHINE_PANEL;
            }
            CHECK_INT(world_get_block(x, y, z), want);
        }
    }

    vec3s s = world_spawn_point();
    CHECK_NEAR(s.x, 256, 1e-4); CHECK_NEAR(s.y, 44.501f, 1e-4); CHECK_NEAR(s.z, 256, 1e-4);
    player_spawn(s);
    player_physics(0.1f);
    CHECK(player.on_ground);
    CHECK_NEAR(player.position.y, 44.501f, 1e-3);
}

// The player starts, and comes back after a loss, in the machine's safe light.
static void check_spawn_claimed(void) {
    light_init();
    light_rebuild_all();
    player_spawn(world_spawn_point());
    vec3s eye = camera.position;
    CHECK(light_claimed((int)floorf(eye.x + 0.5f), (int)floorf(eye.y + 0.5f), (int)floorf(eye.z + 0.5f)) >= CLAIM_LEVEL);
}

// Cells the player can stand in, reached on foot from the spawn: one block up (a jump)
// or one block down per move, so every route also leads back.
static uint8_t walked[WORLD_BLOCKS][CHUNK_SIZE][WORLD_BLOCKS];
static int queue[WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS][3];

static bool can_stand(int x, int y, int z) {
    return SOLID_AT(x, y - 1, z) && !SOLID_AT(x, y, z) && !SOLID_AT(x, y + 1, z);
}

// Walks only beyond one wall (axis, dir) and inside the room, so each wall is judged by its
// own opening. Returns how many blocks past the wall the walk gets.
static int walk_beyond(int axis, int dir) {
    static const int side[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    int head = 0, tail = 0, farthest = 0;
    memset(walked, 0, sizeof walked);
    walked[256][45][256] = 1;
    queue[tail][0] = 256; queue[tail][1] = 45; queue[tail++][2] = 256;
    while (head < tail) {
        int *c = queue[head++];
        for (int i = 0; i < 4; ++i) for (int dy = -1; dy <= 1; ++dy) {
            int n[3] = { c[0] + side[i][0], c[1] + dy, c[2] + side[i][1] };
            int beyond = dir > 0 ? n[axis] - 262 : 250 - n[axis];
            bool in_room = n[0] >= 250 && n[0] <= 262 && n[2] >= 250 && n[2] <= 262;
            if (!in_room && beyond <= 0) continue;
            if (n[0] < 1 || n[2] < 1 || n[0] > WORLD_BLOCKS-2 || n[2] > WORLD_BLOCKS-2) continue;
            if (walked[n[0]][n[1]][n[2]] || !can_stand(n[0], n[1], n[2])) continue;
            if (dy > 0 && SOLID_AT(c[0], c[1] + 2, c[2])) continue;   // head room to jump
            if (dy < 0 && SOLID_AT(n[0], n[1] + 2, n[2])) continue;   // head room to step off
            walked[n[0]][n[1]][n[2]] = 1;
            for (int a = 0; a < 3; ++a) queue[tail][a] = n[a];
            ++tail;
            if (beyond > farthest) farthest = beyond;
        }
    }
    return farthest;
}

static void check_tunnels(int min_walk) {
    long west = 0, east = 0, north = 0, south = 0;
    for (int d = 1; d <= 50; ++d) for (int s = 250; s <= 262; ++s) {
        west  += world_get_block(250 - d, 46, s) == AIR;
        east  += world_get_block(262 + d, 46, s) == AIR;
        north += world_get_block(s, 46, 250 - d) == AIR;
        south += world_get_block(s, 46, 262 + d) == AIR;
    }
    CHECK(west > 0); CHECK(east > 0); CHECK(north > 0); CHECK(south > 0);

    int w = walk_beyond(0, -1), e = walk_beyond(0, 1), n = walk_beyond(2, -1), s = walk_beyond(2, 1);
    printf("seed %u walk past the walls: west %d, east %d, north %d, south %d\n", wrld.seed, w, e, n, s);
    CHECK(w >= min_walk); CHECK(e >= min_walk); CHECK(n >= min_walk); CHECK(s >= min_walk);
}

// The world that WORLD_SEED makes. If this hash changes, the edits in old saves land in different rock.
// Other compilers and processors may round the noise differently, so only Apple silicon is checked.
static void check_world_hash(void) {
#if defined(__APPLE__) && defined(__aarch64__)
    uint64_t h = 1469598103934665603ull; // 64-bit FNV-1a
    for (int i = 0; i < GRID_AREA; ++i)
        for (int b = 0; b < CHUNK_VOLUME; ++b) h = (h ^ wrld.chunks[i].blocks[b]) * 1099511628211ull;
    CHECK_INT(h, (long long)0xcf1cb1ffc510e969ull);
#endif
}

int main(void) {
    // Tiers also work in a hand-built world that was never generated.
    world_fill(STONE);
    check_tiers();

    world_generate(WORLD_SEED);
    check_world_hash();
    CHECK_INT(wrld.seed, WORLD_SEED);
    check_blocks();
    check_starting_agate();
    check_tiers();
    check_room();
    check_spawn_claimed();
    check_tunnels(20);

    // Regenerating restores every block and keeps the chunks' GL names.
    static block_type before[GRID_AREA][CHUNK_VOLUME];
    for (int i = 0; i < GRID_AREA; ++i) memcpy(before[i], wrld.chunks[i].blocks, CHUNK_VOLUME);
    world_set_block(100, 30, 100, LAMP);
    wrld.chunks[5].VAO = 7; wrld.chunks[5].VBO = 9;
    world_generate(WORLD_SEED);
    int changed_chunks = 0;
    for (int i = 0; i < GRID_AREA; ++i) changed_chunks += memcmp(before[i], wrld.chunks[i].blocks, CHUNK_VOLUME) != 0;
    CHECK_INT(changed_chunks, 0);
    CHECK_INT(wrld.chunks[5].VAO, 7); CHECK_INT(wrld.chunks[5].VBO, 9);

    // Other seeds change the cave, and their rooms still have four ways out.
    for (uint32_t seed = WORLD_SEED + 1; seed <= WORLD_SEED + 4; ++seed) {
        world_generate(seed);
        long moved_air = 0, moved_tiers = 0;
        for (int i = 0; i < GRID_AREA; ++i) for (int b = 0; b < CHUNK_VOLUME; ++b) {
            block_type was = before[i][b], now = wrld.chunks[i].blocks[b];
            moved_air += (was == AIR) != (now == AIR);
            moved_tiers += was >= SOFT && was <= HARD && now >= SOFT && now <= HARD && was != now;
        }
        CHECK(moved_air > 1000000);
        CHECK(moved_tiers > 100000);
        check_room();
        check_tunnels(5);
    }

    // Nothing is above the world: the player can't leave through the top.
    world_fill(AIR);
    player_spawn((vec3s){ 100, 60.0f, 100 });
    player.velocity.y = 30.0f;
    player_physics(0.1f);
    CHECK(player.position.y + 1.8f < CHUNK_SIZE - 0.5f);
    PROBE_END();
}
