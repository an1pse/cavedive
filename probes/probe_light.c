#include <stdlib.h>
#include <string.h>
#include "probe.h"

static void carve_x(int x0, int x1, int y, int z) {
    for (int x = x0; x <= x1; ++x) world_set_block(x, y, z, AIR);
}

static void carve_z(int z0, int z1, int x, int y) {
    for (int z = z0; z <= z1; ++z) world_set_block(x, y, z, AIR);
}

static void change_block(int x, int y, int z, block_type b) {
    world_set_block(x, y, z, b);
    light_block_changed(x, y, z);
}

static void check_tint_near(vec3s actual, double x, double y, double z) {
    CHECK_NEAR(actual.x, x, 1e-4);
    CHECK_NEAR(actual.y, y, 1e-4);
    CHECK_NEAR(actual.z, z, 1e-4);
}

// With the lamp of check_fixed at (10, 10, 10), in its corridor along x.
static void check_tint(void) {
    check_tint_near(light_tint_at(30, 30, 30, 1.0f), AMBIENT_R, AMBIENT_G, AMBIENT_B); // inside rock, unlit
    check_tint_near(light_tint_at(-5, 10, 10, 1.0f), AMBIENT_R, AMBIENT_G, AMBIENT_B); // outside the world
    vec3s lit = light_tint_at(10, 10, 10, 1.0f); // level 14
    CHECK(lit.x > lit.y && lit.y > lit.z && lit.x > 1.0f); // warm, and bright enough to clamp
    for (int x = 11; x <= 24; ++x) {
        vec3s next = light_tint_at(x, 10, 10, 1.0f);
        CHECK(next.x < lit.x && next.y < lit.y && next.z < lit.z);
        lit = next;
    }

    // the brightest warm light is at full strength, and only the brighter of the two warm sources counts
    light_set_player(10, 10, 10, 15);
    check_tint_near(light_tint_at(10, 10, 10, 1.0f),
                    3.5 + AMBIENT_R, 3.5 * 0.88 + AMBIENT_G, 3.5 * 0.70 + AMBIENT_B);
    light_set_player(10, 10, 10, 3);
    vec3s both = light_tint_at(10, 10, 10, 1.0f);
    light_set_player(10, 10, 10, 0);
    vec3s lamp = light_tint_at(10, 10, 10, 1.0f);
    check_tint_near(both, lamp.x, lamp.y, lamp.z);
    CHECK(light_tint_at(10, 10, 10, 0.9f).x < lamp.x);

    // the flicker wavers a little around 1, never more than the sum of its two waves
    for (int i = 0; i < 1000; ++i) CHECK_NEAR(light_flicker(i * 0.037f), 1, 0.0451);
}

static void check_fixed(void) {
    // spreads and stops at rock
    world_set_block(10, 10, 10, LAMP);
    light_rebuild_all();
    check_tint();
    CHECK_INT(light_get(LIGHT_FIXED, 10, 10, 10), 14);
    CHECK_INT(light_get(LIGHT_FIXED, 11, 10, 10), 13);
    CHECK_INT(light_get(LIGHT_FIXED, 23, 10, 10), 1);
    CHECK_INT(light_get(LIGHT_FIXED, 24, 10, 10), 0);
    CHECK_INT(light_get(LIGHT_FIXED, 10, 11, 10), 0);
    // around a corner: corridor x 10..20 at z=10, then z 10..20 at x=20
    CHECK_INT(light_get(LIGHT_FIXED, 20, 10, 10), 4);
    CHECK_INT(light_get(LIGHT_FIXED, 20, 10, 13), 1);
    CHECK_INT(light_get(LIGHT_FIXED, 20, 10, 14), 0);
    // a wall at x=15, then digging it
    change_block(15, 10, 10, STONE);
    CHECK_INT(light_get(LIGHT_FIXED, 15, 10, 10), 0);
    CHECK_INT(light_get(LIGHT_FIXED, 16, 10, 10), 0);
    change_block(15, 10, 10, AIR);
    CHECK_INT(light_get(LIGHT_FIXED, 16, 10, 10), 8);
    // removing the lamp
    change_block(10, 10, 10, AIR);
    CHECK_INT(light_get(LIGHT_FIXED, 12, 10, 10), 0);
    CHECK_INT(light_get(LIGHT_FIXED, 23, 10, 10), 0); // the furthest cell it lit
}

static void check_player(void) {
    // separate from the fixed channels, and moves
    light_set_player(20, 10, 10, 8);
    CHECK_INT(light_get(LIGHT_PLAYER, 20, 10, 10), 8);
    CHECK_INT(light_get(LIGHT_PLAYER, 25, 10, 10), 3);
    CHECK_INT(light_get(LIGHT_PLAYER, 28, 10, 10), 0);
    CHECK_INT(light_claimed(20, 10, 10), 0);
    light_set_player(30, 10, 10, 8);
    CHECK_INT(light_get(LIGHT_PLAYER, 22, 10, 10), 0);
    CHECK_INT(light_get(LIGHT_PLAYER, 26, 10, 10), 4);

    // digging and filling next to a source that stays put
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 11, 10), 0);
    change_block(30, 11, 10, AIR);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 11, 10), 7);
    change_block(30, 11, 10, STONE);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 11, 10), 0);
    change_block(33, 10, 10, STONE);
    CHECK_INT(light_get(LIGHT_PLAYER, 32, 10, 10), 6);
    CHECK_INT(light_get(LIGHT_PLAYER, 34, 10, 10), 0);
    change_block(33, 10, 10, AIR);
    CHECK_INT(light_get(LIGHT_PLAYER, 34, 10, 10), 4);

    // a source inside rock is dark, until it is dug out or moves away
    light_set_player(30, 12, 10, 8);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 12, 10), 0);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 10, 10), 0);
    change_block(30, 12, 10, AIR);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 12, 10), 8);
    change_block(30, 12, 10, STONE);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 12, 10), 0);
    light_set_player(30, 10, 10, 8);
    CHECK_INT(light_get(LIGHT_PLAYER, 26, 10, 10), 4);

    // the brightest source reaches 14 cells, and takes all of it along
    light_set_player(15, 10, 10, 15);
    CHECK_INT(light_get(LIGHT_PLAYER, 29, 10, 10), 1);
    light_set_player(14, 10, 10, 15);
    CHECK_INT(light_get(LIGHT_PLAYER, 29, 10, 10), 0);
    CHECK_INT(light_get(LIGHT_PLAYER, 28, 10, 10), 1);

    // outside the world, then off
    light_set_player(-100, 10, 10, 8);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 10, 10), 0);
    light_set_player(30, 10, 10, 5);
    CHECK_INT(light_get(LIGHT_PLAYER, 26, 10, 10), 1);
    light_set_player(30, 10, 10, 0);
    CHECK_INT(light_get(LIGHT_PLAYER, 30, 10, 10), 0);
}

static void check_machine(void) {
    wrld.has_machine = true;
    wrld.machine_light[0] = 30; wrld.machine_light[1] = 10; wrld.machine_light[2] = 10;
    light_rebuild_all();
    CHECK_INT(light_claimed(32, 10, 10), 9);
    CHECK_INT(light_get(LIGHT_GREEN, 32, 10, 10), 9);
    CHECK_INT(light_get(LIGHT_FIXED, 32, 10, 10), 0);
    // green, and steady while warm light flickers
    vec3s glow = light_tint_at(30, 10, 10, 1.0f), later = light_tint_at(30, 10, 10, 0.9f);
    double b = (pow(0.87, 4) - pow(0.87, 15)) / (1 - pow(0.87, 15)); // level 11
    check_tint_near(glow, 0.65 * b + AMBIENT_R, 2.1 * b + AMBIENT_G, 0.95 * b + AMBIENT_B);
    check_tint_near(later, glow.x, glow.y, glow.z);
}

static void check_dirty(void) {
    int lo[3], hi[3];
    light_rebuild_all();
    CHECK(light_take_dirty(lo, hi));
    CHECK(lo[0] == 0 && lo[1] == 0 && lo[2] == 0);
    CHECK(hi[0] == WORLD_BLOCKS-1 && hi[1] == CHUNK_SIZE-1 && hi[2] == WORLD_BLOCKS-1);

    change_block(35, 10, 10, STONE);
    CHECK(light_take_dirty(lo, hi));
    CHECK(lo[0] <= 35 && hi[0] >= 35);
    CHECK(lo[1] >= 0 && lo[2] >= 0);
    CHECK(hi[0] - lo[0] < 64); // local, not the whole world
    CHECK(!light_take_dirty(lo, hi));

    light_set_player(20, 10, 10, 8);
    CHECK(light_take_dirty(lo, hi));
    light_set_player(20, 10, 10, 8);
    CHECK(!light_take_dirty(lo, hi)); // unchanged source
    light_set_player(0, 0, 0, 0);
}

static void check_borders(void) {
    carve_x(60, 70, 10, 10);
    change_block(60, 10, 10, LAMP);
    CHECK_INT(light_get(LIGHT_FIXED, 66, 10, 10), 8);

    carve_x(1, 5, 1, 1);
    world_set_block(1, 1, 1, LAMP);
    light_rebuild_all();
    light_block_changed(1, 1, 1);
    CHECK_INT(light_get(LIGHT_FIXED, 1, 1, 1), 14);
    CHECK_INT(light_get(LIGHT_FIXED, 0, 1, 1), 0);
    CHECK_INT(light_get(LIGHT_FIXED, -1, 1, 1), 0);
    CHECK_INT(light_get(LIGHT_FIXED, WORLD_BLOCKS, 1, 1), 0);
    CHECK_INT(light_get(LIGHT_FIXED, 1, CHUNK_SIZE, 1), 0);
}

static void check_init_again(void) {
    int lo[3], hi[3];
    light_set_player(62, 10, 10, 8);
    light_init();
    long lit = 0;
    for (int z = 0; z < WORLD_BLOCKS; ++z) for (int y = 0; y < CHUNK_SIZE; ++y) for (int x = 0; x < WORLD_BLOCKS; ++x)
        for (int ch = 0; ch < LIGHT_CHANNELS; ++ch) lit += light_get(ch, x, y, z) != 0;
    CHECK_INT(lit, 0);
    light_rebuild_all();
    CHECK_INT(light_get(LIGHT_PLAYER, 62, 10, 10), 0);
    light_take_dirty(lo, hi);
}

// The carved area spans the chunk border at x = 63/64 and touches the world's y = 0 and z = 0 faces.
// The compared region is wider than any light can reach out of it.
enum { AX0 = 50, AX1 = 80, AY1 = 5, AZ1 = 11, RX0 = AX0 - 17, RX1 = AX1 + 17, RY1 = AY1 + 17, RZ1 = AZ1 + 17 };
typedef uint8_t region[LIGHT_CHANNELS][RZ1 + 1][RY1 + 1][RX1 - RX0 + 1];

static void read_region(region out) {
    for (int ch = 0; ch < LIGHT_CHANNELS; ++ch)
        for (int z = 0; z <= RZ1; ++z) for (int y = 0; y <= RY1; ++y) for (int x = RX0; x <= RX1; ++x)
            out[ch][z][y][x - RX0] = light_get(ch, x, y, z);
}

static int roll(int lo, int hi) { return lo + rand() % (hi - lo + 1); }

// Local relighting must equal a full rebuild, and the dirty box must hold every cell that changed.
static void check_local_equals_rebuild(void) {
    static region before, local, full;
    world_fill(STONE);
    wrld.has_machine = true;
    wrld.machine_light[0] = 70; wrld.machine_light[1] = 2; wrld.machine_light[2] = 5;
    srand(7);
    // A third of the rock stays, so light has to wind around it and single blocks matter.
    for (int z = 0; z <= AZ1; ++z) for (int y = 0; y <= AY1; ++y) for (int x = AX0; x <= AX1; ++x)
        if (roll(0, 2)) world_set_block(x, y, z, AIR);
    world_set_block(70, 2, 5, AIR);
    light_init();
    light_rebuild_all();
    read_region(before);

    long changed[LIGHT_CHANNELS] = {0};
    int bad_steps = 0;
    for (int step = 0; step < 200; ++step) {
        int lo[3], hi[3];
        light_take_dirty(lo, hi);
        int x = roll(AX0, AX1), y = roll(0, AY1), z = roll(0, AZ1), kind = roll(0, 9);
        if (kind < 2) light_set_player(x, y, z, roll(0, 15));
        else if (kind < 4) change_block(x, y, z, LAMP);
        else if (kind < 6) {
            // Take a lamp away if there is one; otherwise dig.
            for (int i = 0; i < 400 && world_get_block(x, y, z) != LAMP; ++i) {
                x = roll(AX0, AX1); y = roll(0, AY1); z = roll(0, AZ1);
            }
            change_block(x, y, z, AIR);
        }
        else {
            if (kind == 9) { x = 70; y = 2; z = 5; } // bury or uncover the machine's light
            change_block(x, y, z, world_get_block(x, y, z) == STONE ? AIR : STONE);
        }

        read_region(local);
        bool dirty = light_take_dirty(lo, hi);
        light_rebuild_all();
        read_region(full);

        int wrong = 0, missed = 0;
        for (int ch = 0; ch < LIGHT_CHANNELS; ++ch)
            for (int cz = 0; cz <= RZ1; ++cz) for (int cy = 0; cy <= RY1; ++cy) for (int cx = RX0; cx <= RX1; ++cx) {
                int i = cx - RX0;
                wrong += local[ch][cz][cy][i] != full[ch][cz][cy][i];
                if (local[ch][cz][cy][i] == before[ch][cz][cy][i]) continue;
                ++changed[ch];
                missed += !dirty || cx < lo[0] || cx > hi[0] || cy < lo[1] || cy > hi[1] || cz < lo[2] || cz > hi[2];
            }
        if (wrong || missed) {
            printf("step %d at %d,%d,%d: %d cells differ, %d outside the dirty box\n", step, x, y, z, wrong, missed);
            ++bad_steps;
        }
        memcpy(before, full, sizeof before);
    }
    CHECK_INT(bad_steps, 0);
    printf("cells changed: fixed %ld, green %ld, player %ld\n", changed[0], changed[1], changed[2]);
    for (int ch = 0; ch < LIGHT_CHANNELS; ++ch) CHECK(changed[ch] > 1000); // the series exercised every channel
}

// Light passes through ladders: a lamp under a bridge lights the cell above it.
static void check_bridge(void) {
    for (int z = 110; z <= 120; ++z) for (int y = 8; y <= 12; ++y) carve_x(110, 120, y, z);
    light_rebuild_all();
    change_block(115, 10, 115, BRIDGE_X);
    change_block(115, 9, 115, LAMP);
    CHECK_INT(light_get(LIGHT_FIXED, 115, 10, 115), 13);
    CHECK_INT(light_get(LIGHT_FIXED, 115, 11, 115), 12);
}

static void check_cell_index(void) {
    const int cells[][3] = { { 0, 0, 0 }, { 511, 63, 511 }, { 17, 5, 300 } };
    for (size_t i = 0; i < sizeof cells / sizeof *cells; ++i) {
        int c[3];
        cell_from_index(LIGHT_INDEX(cells[i][0], cells[i][1], cells[i][2]), c);
        for (int a = 0; a < 3; ++a) CHECK_INT(c[a], cells[i][a]);
    }
}

// The machine room is claimed to its corners, and its ceiling lights are sources that a block in their cell only puts out.
static void check_room(void) {
    world_generate(WORLD_SEED);
    light_init();
    light_rebuild_all();
    for (int z = wrld.room_min[2]; z <= wrld.room_max[2]; ++z)
        for (int y = wrld.room_min[1]; y <= wrld.room_max[1]; ++y)
            for (int x = wrld.room_min[0]; x <= wrld.room_max[0]; ++x)
                if (world_get_block(x, y, z) == AIR) {
                    CHECK(territory_claimed(x, y, z));
                    if (y == 46) CHECK(light_claimed(x, y, z) >= CLAIM_LEVEL);
                }
    CHECK(!territory_claimed(256, 46, 300));
    CHECK(!world_in_room(263, 46, 256));
    CHECK(world_in_room(262, 49, 262));
    for (int i = 0; i < ROOM_LIGHTS; ++i) {
        const int *c = wrld.room_lights[i];
        CHECK_INT(light_get(LIGHT_FIXED, c[0], c[1], c[2]), ROOM_LIGHT_LEVEL);
    }
    change_block(252, 49, 252, STONE);
    CHECK_INT(light_get(LIGHT_FIXED, 252, 49, 252), 0);
    CHECK(light_get(LIGHT_FIXED, 251, 49, 252) < 14);
    change_block(252, 49, 252, AIR);
    CHECK_INT(light_get(LIGHT_FIXED, 252, 49, 252), ROOM_LIGHT_LEVEL);
    CHECK_INT(light_get(LIGHT_FIXED, 251, 49, 252), ROOM_LIGHT_LEVEL - 1);

    wrld.has_machine = false;
    CHECK(!world_in_room(256, 46, 256));
    light_rebuild_all();
    CHECK_INT(light_get(LIGHT_FIXED, 256, 49, 256), 0);
}

// The world and its light are allocated once, however many games are started.
static void check_memory(void) {
    size_t before = arena_used(&permanent);
    CHECK(before >= GRID_AREA * sizeof(vx_chunk) + 3 * (size_t)WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS);
    for (int i = 0; i < 3; ++i) { world_generate(WORLD_SEED + i); light_init(); light_rebuild_all(); }
    CHECK_INT(arena_used(&permanent), before);
}

int main(void) {
    world_fill(STONE);
    wrld.has_machine = false;
    light_init();
    carve_x(10, 40, 10, 10);
    carve_z(10, 20, 20, 10);

    check_fixed();
    check_player();
    check_machine();
    check_dirty();
    check_borders();
    check_init_again();
    check_local_equals_rebuild();
    check_bridge();
    check_cell_index();
    check_room();
    check_memory();
    PROBE_END();
}
