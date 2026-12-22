#include <time.h>
#include "probe.h"

static void air_box(int x0, int y0, int z0, int x1, int y1, int z1) {
    for (int z = z0; z <= z1; ++z) for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) world_write_block(x, y, z, AIR);
}

static void empty_pool(void) { reach_fill((int[3]){ 0, 0, 0 }); } // blocks written since aren't edits

// Solid rock with a tunnel 1 wide and 2 high along x from 100 to 130 at y 30, z 100.
static void tunnel(void) {
    world_fill(STONE);
    air_box(100, 30, 100, 130, 31, 100);
    empty_pool();
}

static int dist_to(int gx, int gy, int gz, int x, int y, int z) { return flood_dist(flood_to((int[3]){ gx, gy, gz }), x, y, z); }

static void test_tunnel(void) {
    tunnel();
    const int goal[3] = { 100, 30, 100 };
    const flood *f = flood_to(goal);
    CHECK_INT(flood_dist(f, 100, 30, 100), 0); CHECK_INT(flood_dist(f, 110, 30, 100), 10);
    CHECK_INT(flood_dist(f, 124, 30, 100), 24); CHECK_INT(flood_dist(f, 125, 30, 100), FLOOD_NONE);
    CHECK_INT(flood_dist(f, 110, 31, 100), FLOOD_NONE); // no headroom one up
    CHECK_INT(flood_dist(f, -1, 30, 100), FLOOD_NONE); CHECK_INT(flood_dist(f, 400, 30, 400), FLOOD_NONE);
    int n[3];
    CHECK(flood_next(f, (int[3]){ 110, 30, 100 }, n)); CHECK_INT(n[0], 109); CHECK_INT(n[1], 30); CHECK_INT(n[2], 100);
    CHECK(!flood_next(f, goal, n));
    CHECK(!flood_next(f, (int[3]){ 110, 31, 100 }, n));
}

// 6 along x, then 6 along z.
static void test_bend(void) {
    world_fill(STONE);
    air_box(100, 30, 100, 106, 31, 100); air_box(106, 30, 100, 106, 31, 106);
    empty_pool();
    CHECK_INT(dist_to(100, 30, 100, 106, 30, 106), 12);
}

static void test_what_passes(void) {
    const struct { block_type b; bool passes; } cases[] = {
        { LAMP, true }, { CACHE, true }, { LADDER_PZ, true }, { BEACON, true }, { BRIDGE_X, false }, { STONE, false } };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i)
        for (int y = 30; y <= 31; ++y) { // in the foot cell, then the head cell
            tunnel();
            world_write_block(105, y, 100, cases[i].b);
            CHECK_INT(dist_to(100, 30, 100, 110, 30, 100), cases[i].passes ? 10 : FLOOD_NONE);
        }
}

static void test_goal_moves(void) {
    tunnel();
    CHECK_INT(dist_to(110, 31, 100, 110, 30, 100), 0);        // the head cell: the goal is the one below
    CHECK_INT(dist_to(110, 29, 100, 110, 30, 100), 0);        // in the floor: the one above
    CHECK_INT(dist_to(110, 30, 102, 110, 30, 100), 0);        // 2 to the side
    CHECK_INT(dist_to(110, 30, 103, 110, 30, 100), FLOOD_NONE); // 3 is too far
    // 1 above beats 2 below
    world_fill(STONE);
    air_box(100, 28, 100, 100, 29, 100); air_box(100, 31, 100, 100, 32, 100);
    empty_pool();
    CHECK_INT(dist_to(100, 30, 100, 100, 31, 100), 0); CHECK_INT(dist_to(100, 30, 100, 100, 28, 100), FLOOD_NONE);
    // 1 below and 1 to the side fit alike: below wins
    world_fill(STONE);
    air_box(100, 29, 100, 100, 30, 100); air_box(101, 30, 100, 101, 31, 100);
    empty_pool();
    CHECK_INT(dist_to(100, 30, 100, 100, 29, 100), 0); CHECK_INT(dist_to(100, 30, 100, 101, 30, 100), FLOOD_NONE);
}

static void test_pool(void) {
    tunnel();
    const int first[3] = { 100, 30, 100 };
    CHECK(!flood_ready(first));
    const flood *f = flood_to(first);
    CHECK(flood_ready(first));
    for (int i = 1; i <= 7; ++i) flood_to((int[3]){ 100 + i, 30, 100 });
    CHECK(flood_ready(first)); CHECK_INT(flood_dist(f, 110, 30, 100), 10);
    flood_to((int[3]){ 108, 30, 100 }); // the eighth other goal
    CHECK(!flood_ready(first)); CHECK(flood_ready((int[3]){ 101, 30, 100 }));
    CHECK_INT(dist_to(100, 30, 100, 110, 30, 100), 10);
    // asking again keeps a flood: the oldest goes instead
    tunnel();
    for (int i = 0; i < 8; ++i) flood_to((int[3]){ 100 + i, 30, 100 });
    flood_to(first);
    flood_to((int[3]){ 108, 30, 100 });
    CHECK(flood_ready(first)); CHECK(!flood_ready((int[3]){ 101, 30, 100 }));
}

// A new or loaded world has the same count of edits as the last, so reach_fill has to forget the floods.
static void test_new_world_forgotten(void) {
    tunnel();
    const int goal[3] = { 100, 30, 100 };
    CHECK_INT(flood_dist(flood_to(goal), 110, 30, 100), 10);
    world_write_block(105, 30, 100, STONE);
    CHECK(flood_ready(goal));
    reach_fill(goal);
    CHECK(!flood_ready(goal));
    CHECK_INT(flood_dist(flood_to(goal), 110, 30, 100), FLOOD_NONE);
    CHECK(reach_has(104, 30, 100)); CHECK(!reach_has(106, 30, 100)); CHECK(!reach_has(104, 31, 100));
}

// Two parallel tunnels with one block of rock between, joined 20 steps away.
static void test_dug_wall(void) {
    world_fill(STONE);
    air_box(100, 30, 100, 120, 31, 100); air_box(100, 30, 102, 120, 31, 102); air_box(120, 30, 101, 120, 31, 101);
    empty_pool();
    const int goal[3] = { 110, 30, 100 };
    CHECK(dist_to(110, 30, 100, 110, 30, 102) >= 20);
    world_set_block(110, 30, 101, AIR); world_set_block(110, 31, 101, AIR);
    CHECK(!flood_ready(goal));
    CHECK_INT(flood_dist(flood_to(goal), 110, 30, 102), 2); // the new way at once
}

static void test_edges(void) {
    world_fill(AIR);
    empty_pool();
    const int far = WORLD_BLOCKS - 1, top = CHUNK_SIZE - 1;
    CHECK(body_fits(0, 0, 0)); CHECK(!body_fits(0, top, 0)); CHECK(!body_fits(-1, 0, 0)); CHECK(!body_fits(0, -1, 0));
    CHECK(!body_fits(far + 1, 0, 0));
    CHECK_INT(dist_to(0, 0, 0, 3, 3, 3), 9); CHECK_INT(dist_to(0, 0, 0, -1, 0, 0), FLOOD_NONE);
    CHECK_INT(dist_to(far, top, far, far, top - 1, far), 0); CHECK_INT(dist_to(far, top, far, far, top, far), FLOOD_NONE);
    CHECK_INT(dist_to(-1, 0, far + 1, 0, 0, far), 0); // outside, within 2
    CHECK_INT(dist_to(-100, 30, 100, 0, 30, 100), FLOOD_NONE);
    CHECK(reach_has(0, 0, 0)); CHECK(reach_has(far, top - 1, far));
    CHECK(!reach_has(0, top, 0)); CHECK(!reach_has(-1, 0, 0)); CHECK(!reach_has(0, 0, far + 1));
}

static double ms_since(const struct timespec *t0) {
    struct timespec t1;
    timespec_get(&t1, TIME_UTC);
    return (t1.tv_sec - t0->tv_sec) * 1e3 + (t1.tv_nsec - t0->tv_nsec) / 1e6;
}

static void test_real_world(void) {
    world_generate(WORLD_SEED);
    const int from[3] = { 256, 45, 258 };
    struct timespec t0;
    timespec_get(&t0, TIME_UTC);
    for (int i = 0; i < 5; ++i) reach_fill(from);
    double reach_ms = ms_since(&t0) / 5;
    int fit = 0, reached = 0;
    static int open[4096][3]; // every 101st reached cell
    int n_open = 0;
    for (int z = 0; z < WORLD_BLOCKS; ++z) for (int y = 0; y < CHUNK_SIZE; ++y) for (int x = 0; x < WORLD_BLOCKS; ++x) {
        if (!body_fits(x, y, z)) continue;
        ++fit;
        if (!reach_has(x, y, z)) continue;
        if (reached++ % 101 == 0 && n_open < 4096) { open[n_open][0] = x; open[n_open][1] = y; open[n_open][2] = z; ++n_open; }
    }
    CHECK(reached > fit * 0.9); CHECK(reached < fit);
    // The most open of the samples: 9 goals in turn, so that every flood_to fills.
    int best[9][3], cells[9] = {0};
    for (int i = 0; i < n_open; ++i) {
        const flood *f = flood_to(open[i]);
        int n = 0;
        for (int dz = -FLOOD_RADIUS; dz <= FLOOD_RADIUS; ++dz)
            for (int dy = -FLOOD_RADIUS; dy <= FLOOD_RADIUS; ++dy)
                for (int dx = -FLOOD_RADIUS; dx <= FLOOD_RADIUS; ++dx)
                    n += flood_dist(f, open[i][0] + dx, open[i][1] + dy, open[i][2] + dz) != FLOOD_NONE;
        int least = 0;
        for (int k = 1; k < 9; ++k) if (cells[k] < cells[least]) least = k;
        if (n > cells[least]) { cells[least] = n; for (int a = 0; a < 3; ++a) best[least][a] = open[i][a]; }
    }
    CHECK(cells[8] > 0);
    timespec_get(&t0, TIME_UTC);
    for (int i = 0; i < 90; ++i) flood_to(best[i % 9]);
    double fill_ms = ms_since(&t0) / 90;
    int most = 0;
    for (int k = 0; k < 9; ++k) if (cells[k] > most) most = cells[k];
    printf("reach_fill %.1f ms (%d of %d bodies); one fill in open cave %.3f ms (up to %d cells)\n",
           reach_ms, reached, fit, fill_ms, most);
}

int main(void) {
    test_tunnel();
    test_bend();
    test_what_passes();
    test_goal_moves();
    test_pool();
    test_new_world_forgotten();
    test_dug_wall();
    test_edges();
    test_real_world();
    PROBE_END();
}
