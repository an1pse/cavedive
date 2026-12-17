#include <string.h>
#include "probe.h"

static game_state g;

static void air_box(int x0, int y0, int z0, int x1, int y1, int z1) {
    for (int z = z0; z <= z1; ++z) for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) world_set_block(x, y, z, AIR);
}

// Solid rock again, no ladders placed, four in stock and one in hand, the player far away.
static void reset(void) {
    world_fill(STONE);
    light_init();
    placed_ladders.count = 0;
    game_new(&g); g.ladders = 4; game_select(&g, HELD_LADDER);
    player_spawn((vec3s){ 400, 30, 400 });
}

// The direction the camera has at this yaw and pitch, in degrees.
static vec3s look(float yaw, float pitch) {
    return glms_vec3_normalize((vec3s){ cosf(to_radian(yaw)) * cosf(to_radian(pitch)), sinf(to_radian(pitch)),
                                        sinf(to_radian(yaw)) * cosf(to_radian(pitch)) });
}

// What a player with the feet there would place.
static ladder_plan plan_from(float x, float y, float z, float yaw, float pitch) {
    return ladder_plan_for((vec3s){ x, y + 1.62f, z }, look(yaw, pitch), (vec3s){ x, y, z });
}

static void check_plan(ladder_plan p, ladder_form form, block_type type, int x, int y, int z, int length) {
    CHECK_INT(p.form, form); CHECK_INT(p.type, type); CHECK_INT(p.length, length);
    CHECK_INT(p.start[0], x); CHECK_INT(p.start[1], y); CHECK_INT(p.start[2], z);
}

static void test_types(void) {
    int wall = 0, bridge = 0;
    for (int b = AIR; b < BLOCK_COUNT; ++b) {
        wall += block_is_wall_ladder(b);
        bridge += block_is_bridge(b);
        CHECK_INT(block_is_ladder(b), block_is_wall_ladder(b) || block_is_bridge(b));
        if (block_is_ladder(b)) { CHECK(!block_solid(b)); CHECK(!block_is_machine(b)); CHECK_INT(block_rock_tier(b), -1); }
    }
    CHECK_INT(wall, 4); CHECK_INT(bridge, 2);
    CHECK_INT(LADDER_PX, AGATE_HARD + 1); // saves and the atlas depend on the numbers
}

static void test_up(void) {
    reset();
    air_box(10, 10, 10, 20, 20, 20);
    ladder_plan p = ladder_plan_for((vec3s){ 15, 11.62f, 15 }, (vec3s){ -1, 0, 0 }, (vec3s){ 15, 9.501f, 15 });
    check_plan(p, LADDER_UP, LADDER_NX, 10, 10, 15, 8);
    check_plan(plan_from(15, 9.501f, 15, 0, 0), LADDER_UP, LADDER_PX, 20, 10, 15, 8);
    check_plan(plan_from(15, 9.501f, 15, 90, 0), LADDER_UP, LADDER_PZ, 15, 10, 20, 8);
    check_plan(plan_from(15, 9.501f, 15, -90, 0), LADDER_UP, LADDER_NZ, 15, 10, 10, 8);
    CHECK_INT(plan_from(13, 9.501f, 15, 0, 0).form, LADDER_NONE); // the wall is out of reach

    // the wall ends: the top is level with the ledge
    air_box(9, 14, 15, 9, 20, 15);
    p = ladder_plan_for((vec3s){ 15, 11.62f, 15 }, (vec3s){ -1, 0, 0 }, (vec3s){ 15, 9.501f, 15 });
    CHECK_INT(p.length, 4);

    // place, then dig any cell back: the whole ladder, and the stock as before
    CHECK(ladder_place(&g, &p)); CHECK_INT(g.ladders, 3); CHECK_INT((int)placed_ladders.count, 1);
    for (int y = 10; y <= 13; ++y) CHECK(world_get_block(10, y, 15) == LADDER_NX);
    CHECK(ladders_consistent());
    CHECK(ladder_take(&g, 10, 12, 15)); CHECK_INT(g.ladders, 4); CHECK_INT((int)placed_ladders.count, 0);
    for (int y = 10; y <= 13; ++y) CHECK(world_get_block(10, y, 15) == AIR);
    CHECK(ladders_consistent());

    // nothing behind the lowest cell: no ladder, however good the wall above it is
    world_set_block(9, 10, 15, AIR);
    CHECK_INT(plan_from(15, 9.501f, 15, 180, 0).form, LADDER_NONE);

    // a ceiling ends it
    reset(); air_box(10, 10, 10, 20, 14, 20);
    CHECK_INT(plan_from(15, 9.501f, 15, 180, 0).length, 5);
    // the ground is looked for in 8 cells, the aimed one included
    reset(); air_box(10, 10, 10, 20, 30, 20);
    check_plan(plan_from(15, 15.4f, 15, 180, 0), LADDER_UP, LADDER_NX, 10, 10, 15, 8);
    CHECK_INT(plan_from(15, 16.4f, 15, 180, 0).form, LADDER_NONE);
    // an eye inside rock sees no face
    CHECK_INT(ladder_plan_for((vec3s){ 40, 40, 40 }, (vec3s){ 1, 0, 0 }, (vec3s){ 40, 38, 40 }).form, LADDER_NONE);
}

static void test_up_past_objects(void) {
    // a lamp in the way: the ladder stops below it, and a cache or a ladder does the same
    static const block_type objects[] = { LAMP, CACHE, LADDER_PZ, BRIDGE_X };
    for (int i = 0; i < 4; ++i) {
        reset(); air_box(10, 10, 10, 20, 20, 20); world_set_block(10, 13, 16, objects[i]);
        ladder_plan p = ladder_plan_for((vec3s){ 15, 11.62f, 16 }, (vec3s){ -1, 0, 0 }, (vec3s){ 15, 9.501f, 16 });
        CHECK(p.form == LADDER_UP); CHECK_INT(p.length, 3);
        // aimed at the object's own cell, and at the one above it: of the four, only a bridge carries a ladder
        world_set_block(10, 13, 16, AIR); world_set_block(10, 11, 16, objects[i]);
        CHECK_INT(plan_from(15, 9.501f, 16, 180, 0).form, LADDER_NONE);
        p = plan_from(15, 9.501f, 16, 180, 12);
        if (objects[i] == BRIDGE_X) check_plan(p, LADDER_UP, LADDER_NX, 10, 12, 16, 8);
        else CHECK_INT(p.form, LADDER_NONE);
    }
}

static void test_across(void) {
    // a room with a trench across it, five deep
    reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 5, 10, 16, 9, 20);
    const vec3s eye = { 12, 11.12f, 15 }, feet = { 12, 9.501f, 15 };
    ladder_plan p = ladder_plan_for(eye, (vec3s){ 0.985f, -0.174f, 0 }, feet);
    check_plan(p, LADDER_ACROSS, BRIDGE_X, 13, 9, 15, 4);
    check_plan(plan_from(17, 9.501f, 15, 180, 0), LADDER_ACROSS, BRIDGE_X, 13, 9, 15, 4); // from the other side, the same cells
    // between -45 and +20 degrees
    CHECK_INT(plan_from(12, 9.501f, 15, 0, 19).form, LADDER_ACROSS); CHECK(plan_from(12, 9.501f, 15, 0, 21).form != LADDER_ACROSS);
    CHECK_INT(plan_from(12, 9.501f, 15, 0, -44).form, LADDER_ACROSS); CHECK(plan_from(12, 9.501f, 15, 0, -46).form != LADDER_ACROSS);

    CHECK(ladder_place(&g, &p)); CHECK(ladders_consistent());
    for (int x = 13; x <= 16; ++x) CHECK(world_get_block(x, 9, 15) == BRIDGE_X);
    CHECK(ladder_take(&g, 16, 9, 15)); CHECK_INT(g.ladders, 4);

    // along z
    reset(); air_box(10, 10, 10, 20, 20, 20); air_box(10, 5, 13, 20, 9, 16);
    check_plan(plan_from(15, 9.501f, 12, 90, 0), LADDER_ACROSS, BRIDGE_Z, 15, 9, 13, 4);
    check_plan(plan_from(15, 9.501f, 17, -90, 0), LADDER_ACROSS, BRIDGE_Z, 15, 9, 13, 4);

    // the far edge: free above, and nothing in the way before it
    world_set_block(15, 10, 17, STONE); CHECK(plan_from(15, 9.501f, 12, 90, 0).form != LADDER_ACROSS);
    world_set_block(15, 10, 17, AIR); world_set_block(15, 9, 15, LAMP); CHECK(plan_from(15, 9.501f, 12, 90, 0).form != LADDER_ACROSS);

    // 8 cells reach, 9 and 10 don't
    for (int width = 8; width <= 10; ++width) {
        reset(); air_box(10, 10, 10, 30, 20, 20); air_box(13, 5, 10, 12 + width, 9, 20);
        p = ladder_plan_for(eye, (vec3s){ 0.985f, -0.174f, 0 }, feet);
        CHECK_INT(p.form == LADDER_ACROSS, width == 8);
        if (width == 8) CHECK_INT(p.length, 8);
    }
}

// The bridge starts right after the block that holds the player up.
static void test_across_footing(void) {
    reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 5, 10, 16, 9, 20);
    for (float x = 11.6f; x < 12.75f; x += 0.1f) // from well on the block to leaning over the lip
        check_plan(plan_from(x, 9.501f, 15, 0, 0), LADDER_ACROSS, BRIDGE_X, 13, 9, 15, 4);
    for (float x = 17.4f; x > 16.25f; x -= 0.1f)
        check_plan(plan_from(x, 9.501f, 15, 180, 0), LADDER_ACROSS, BRIDGE_X, 13, 9, 15, 4);
    // too far out for the lip to hold, or held by it but turned towards it
    CHECK(plan_from(12.85f, 9.501f, 15, 0, 0).form != LADDER_ACROSS); CHECK(plan_from(14, 9.501f, 15, 0, 0).form != LADDER_ACROSS);
    CHECK(plan_from(12.7f, 9.501f, 15, 180, 0).form != LADDER_ACROSS);
    // one block back from the lip there is ground ahead
    CHECK(plan_from(11.3f, 9.501f, 15, 0, 0).form != LADDER_ACROSS);
    // in mid-air, over the lip or past it
    static const float heights[] = { 9.4f, 9.6f, 9.9f, 10.2f, 10.45f, 10.501f };
    for (int i = 0; i < 6; ++i) {
        CHECK(plan_from(12, heights[i], 15, 0, 0).form != LADDER_ACROSS);
        CHECK(plan_from(12.7f, heights[i], 15, 0, 0).form != LADDER_ACROSS);
    }
    // on a wall ladder in the trench, at any height up to the floor's
    for (int y = 5; y <= 8; ++y) world_set_block(13, y, 15, LADDER_NX);
    for (float y = 4.6f; y < 9.4f; y += 0.1f) CHECK(plan_from(13, y, 15, 0, 0).form != LADDER_ACROSS);
    CHECK(plan_from(13, 8.501f, 15, 0, 0).form != LADDER_ACROSS); // feet level with its top cell

    // from the end of a bridge, the next one goes on
    reset(); air_box(10, 10, 10, 30, 20, 20); air_box(13, 5, 10, 22, 9, 20);
    for (int x = 13; x <= 16; ++x) world_set_block(x, 9, 15, BRIDGE_X);
    check_plan(plan_from(16, 9.501f, 15, 0, 0), LADDER_ACROSS, BRIDGE_X, 17, 9, 15, 6);
    check_plan(plan_from(16.7f, 9.501f, 15, 0, 0), LADDER_ACROSS, BRIDGE_X, 17, 9, 15, 6);

    // standing in the trench, head in the bridge's row: refused, and no ladder spent
    reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 5, 10, 16, 9, 20);
    world_set_block(13, 8, 15, STONE); player_spawn((vec3s){ 13, 8.501f, 15 });
    CHECK(player_overlaps_block(13, 9, 15));
    ladder_plan p = ladder_plan_for((vec3s){ 12, 11.12f, 15 }, (vec3s){ 0.985f, -0.174f, 0 }, (vec3s){ 12, 9.501f, 15 });
    CHECK(p.form != LADDER_ACROSS); CHECK_INT(g.ladders, 4);
    // leaning over the lip, the feet are above the bridge's row
    world_set_block(13, 8, 15, AIR); player_spawn((vec3s){ 12.7f, 9.501f, 15 });
    CHECK_INT(plan_from(12.7f, 9.501f, 15, 0, 0).form, LADDER_ACROSS);
}

static void test_down(void) {
    reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 5, 10, 16, 9, 20);
    const vec3s eye = { 12, 11.12f, 15 }, steep = { 0.174f, -0.985f, 0 }, feet = { 12, 9.501f, 15 }; // pitch -80
    check_plan(ladder_plan_for(eye, steep, feet), LADDER_DOWN, LADDER_NX, 13, 5, 15, 5);
    check_plan(plan_from(17, 9.501f, 15, 180, -80), LADDER_DOWN, LADDER_PX, 16, 5, 15, 5);
    // a wall ladder may pass through the player
    player_spawn((vec3s){ 12.7f, 9.501f, 15 }); CHECK_INT(ladder_plan_for(eye, steep, feet).form, LADDER_DOWN);
    // steeper than -45 degrees only: both rays hit the lip's top
    check_plan(plan_from(10.8f, 9.501f, 15, 0, -46), LADDER_DOWN, LADDER_NX, 13, 5, 15, 5);
    CHECK_INT(plan_from(10.8f, 9.501f, 15, 0, -44).form, LADDER_NONE);
    // facing along the trench, or away from it, there is no drop
    CHECK_INT(plan_from(12, 9.501f, 15, 90, -80).form, LADDER_NONE); CHECK_INT(plan_from(12, 9.501f, 15, 180, -80).form, LADDER_NONE);

    reset(); air_box(10, 10, 10, 20, 20, 20); air_box(10, 5, 13, 20, 9, 16);
    check_plan(plan_from(15, 9.501f, 12, 90, -80), LADDER_DOWN, LADDER_NZ, 15, 5, 13, 5);
    check_plan(plan_from(15, 9.501f, 17, -90, -80), LADDER_DOWN, LADDER_PZ, 15, 5, 16, 5);

    // a step down of one block is no drop; two to eight cells are; more has no ground in reach
    for (int depth = 1; depth <= 10; ++depth) {
        reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 10 - depth, 10, 16, 9, 20);
        ladder_plan p = ladder_plan_for(eye, steep, feet);
        CHECK_INT(p.form == LADDER_DOWN, depth >= 2 && depth <= 8);
        if (p.form == LADDER_DOWN) { CHECK_INT(p.length, depth); CHECK_INT(p.start[1], 10 - depth); }
    }

    // it may end on a bridge or on a ladder that faces the same way, not on another one or a lamp
    static const block_type below[] = { BRIDGE_X, BRIDGE_Z, LADDER_NX, LADDER_PX, LADDER_PZ, LADDER_NZ, LAMP, CACHE };
    for (int i = 0; i < 8; ++i) {
        reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 0, 10, 16, 9, 20);
        world_set_block(13, 4, 15, below[i]);
        ladder_plan p = ladder_plan_for(eye, steep, feet);
        CHECK_INT(p.form, i < 3 ? LADDER_DOWN : LADDER_NONE);
        if (i < 3) check_plan(p, LADDER_DOWN, LADDER_NX, 13, 5, 15, 5);
    }
}

static void test_stacking(void) {
    reset(); air_box(10, 10, 10, 20, 40, 20);
    ladder_plan p = ladder_plan_for((vec3s){ 15, 11.62f, 15 }, (vec3s){ -1, 0, 0 }, (vec3s){ 15, 9.501f, 15 });
    CHECK(ladder_place(&g, &p)); // y 10..17
    ladder_plan q = ladder_plan_for((vec3s){ 10.4f, 19.5f, 15 }, (vec3s){ -1, 0, 0 }, (vec3s){ 10.4f, 17.9f, 15 });
    check_plan(q, LADDER_UP, LADDER_NX, 10, 18, 15, 8); CHECK(ladder_place(&g, &q));
    CHECK_INT((int)placed_ladders.count, 2); CHECK_INT(g.ladders, 2); CHECK(ladders_consistent());

    const ladder_record *low = ladder_at(10, 17, 15), *high = ladder_at(10, 18, 15);
    CHECK(low && high && low != high);
    CHECK(low && low->start[1] == 10 && low->length == 8); CHECK(high && high->start[1] == 18 && high->length == 8);
    CHECK(ladder_at(10, 10, 15) == low); CHECK(ladder_at(10, 25, 15) == high);
    CHECK(!ladder_at(10, 9, 15)); CHECK(!ladder_at(10, 26, 15)); CHECK(!ladder_at(11, 12, 15)); CHECK(!ladder_at(10, 12, 16));

    // digging the upper one leaves the lower one whole
    CHECK(ladder_take(&g, 10, 19, 15)); CHECK_INT((int)placed_ladders.count, 1); CHECK_INT(g.ladders, 3);
    for (int y = 10; y <= 17; ++y) CHECK(world_get_block(10, y, 15) == LADDER_NX);
    CHECK(world_get_block(10, 18, 15) == AIR); CHECK(ladders_consistent());
    // and the other way round, the upper one stays up
    CHECK(ladder_place(&g, &q)); CHECK(ladder_take(&g, 10, 17, 15)); CHECK_INT((int)placed_ladders.count, 1);
    for (int y = 18; y <= 25; ++y) CHECK(world_get_block(10, y, 15) == LADDER_NX);
    CHECK(world_get_block(10, 17, 15) == AIR); CHECK(ladders_consistent());
}

static void test_stock(void) {
    reset(); air_box(10, 10, 10, 20, 20, 20);
    ladder_plan p = plan_from(15, 9.501f, 15, 180, 0), none = { 0 };
    CHECK(!ladder_place(&g, &none)); CHECK_INT(g.ladders, 4); CHECK_INT((int)placed_ladders.count, 0);
    CHECK(!ladder_take(&g, 15, 15, 15)); CHECK_INT(g.ladders, 4);
    g.ladders = 2;
    CHECK(ladder_place(&g, &p)); CHECK(g.held == HELD_LADDER);
    ladder_plan q = plan_from(15, 9.501f, 15, 0, 0);
    CHECK(ladder_place(&g, &q)); CHECK_INT(g.ladders, 0); CHECK(g.held == HELD_TOOL); CHECK(game_valid(&g));
    ladder_plan r = plan_from(15, 9.501f, 15, 90, 0);
    CHECK_INT(r.form, LADDER_UP); CHECK(!ladder_place(&g, &r)); CHECK_INT(g.ladders, 0); CHECK_INT((int)placed_ladders.count, 2);
    CHECK(world_get_block(r.start[0], r.start[1], r.start[2]) == AIR);
    // taking one back doesn't change what is in hand
    game_select(&g, HELD_LAMP); CHECK(ladder_take(&g, 10, 10, 15)); CHECK(g.held == HELD_LAMP); CHECK_INT(g.ladders, 1);
    // nor does placing the last one with something else in hand
    CHECK(ladder_place(&g, &p)); CHECK(g.held == HELD_LAMP);
}

static void test_consistency(void) {
    reset(); air_box(10, 10, 10, 20, 20, 20);
    ladder_plan p = plan_from(15, 9.501f, 15, 180, 0);
    CHECK(ladder_place(&g, &p)); CHECK(ladders_consistent());
    world_set_block(10, 12, 15, AIR); CHECK(!ladders_consistent());       // a cell is missing
    world_set_block(10, 12, 15, LADDER_PX); CHECK(!ladders_consistent()); // or of another type
    world_set_block(10, 12, 15, LADDER_NX); CHECK(ladders_consistent());
    world_set_block(300, 12, 300, BRIDGE_Z); CHECK(!ladders_consistent()); // a cell without a record
    // A cell in two records, and as many without one.
    ladder_record twice = { .start = { 10, 17, 15 }, .type = LADDER_NX, .length = 1 };
    nob_da_append(&placed_ladders, twice); CHECK(!ladders_consistent());
    world_set_block(300, 12, 300, AIR); CHECK(!ladders_consistent());
    placed_ladders.count = 1; CHECK(ladders_consistent());
    ladder_record empty = { .start = { 30, 30, 30 }, .type = LADDER_NX, .length = 0 };
    nob_da_append(&placed_ladders, empty); CHECK(!ladders_consistent());
    placed_ladders.count = 1;
}

// In a cave of random blocks, whatever is planned can be placed, and digging gives it all back.
static void test_random_cave(void) {
    reset();
    uint32_t random = 1;
    int placed[4] = { 0 }, stock = g.ladders = 100;
    for (int i = 0; i < 24 * 24 * 24; ++i) {
        random = random * 1664525u + 1013904223u;
        if ((random >> 16) % 4) world_set_block(100 + i % 24, 20 + i / 24 % 24, 100 + i / 576, AIR);
    }
    for (int i = 0; i < 6000; ++i) {
        float at[5];
        for (int k = 0; k < 5; ++k) { random = random * 1664525u + 1013904223u; at[k] = (random >> 16) / 65536.0f; }
        const float y = 20.501f + (int)(at[1] * 22);
        ladder_plan p = plan_from(100 + at[0] * 23, y, 100 + at[2] * 23, at[3] * 360, at[4] * 178 - 89);
        if (p.form == LADDER_NONE) continue;
        CHECK(p.length >= 1 && p.length <= LADDER_MAX);
        const ladder_record r = { .start = { p.start[0], p.start[1], p.start[2] }, .type = p.type, .length = p.length };
        int c[3];
        for (int k = 0; k < p.length; ++k) { ladder_cell(&r, k, c); CHECK(world_free_at(c[0], c[1], c[2])); }
        CHECK(ladder_place(&g, &p)); ++placed[p.form];
        for (int k = 0; k < p.length; ++k) { ladder_cell(&r, k, c); CHECK(world_get_block(c[0], c[1], c[2]) == p.type); }
        if (i % 3 == 0 || g.ladders == 0) { ladder_cell(&r, i % p.length, c); CHECK(ladder_take(&g, c[0], c[1], c[2])); }
        if (placed_ladders.count > 20) {
            ladder_cell(&placed_ladders.items[i % 20], 0, c); CHECK(ladder_take(&g, c[0], c[1], c[2]));
        }
        CHECK_INT(g.ladders + (int)placed_ladders.count, stock);
        if (i % 50 == 0) CHECK(ladders_consistent());
    }
    CHECK(ladders_consistent());
    for (int f = LADDER_UP; f <= LADDER_ACROSS; ++f) CHECK(placed[f] > 10);
    printf("random cave: up %d, down %d, across %d\n", placed[LADDER_UP], placed[LADDER_DOWN], placed[LADDER_ACROSS]);
}

// A hash of every chunk's mesh.
static void mesh_hashes(uint32_t out[GRID_AREA]) {
    for (int i = 0; i < GRID_AREA; ++i) {
        vx_mesh *m = &wrld.chunks[i].mesh;
        chunk_mesh(&wrld.chunks[i]);
        out[i] = 2166136261u;
        for (size_t k = 0; k < m->count * sizeof *m->items; ++k) out[i] = (out[i] ^ ((unsigned char *)m->items)[k]) * 16777619u;
        chunk_mesh_release(&wrld.chunks[i]);
    }
}

// Plans, places and takes a ladder. ladder_affected_chunks must list `chunks` different ones, those whose mesh changes included.
static void check_remesh(ladder_plan p, int length, int chunks, int changed) {
    static uint32_t empty[GRID_AREA], with[GRID_AREA], after[GRID_AREA];
    CHECK_INT(p.length, length);
    mesh_hashes(empty);
    CHECK(ladder_place(&g, &p)); CHECK(ladders_consistent()); CHECK_INT(g.ladders, 3);
    const ladder_record *r = ladder_at(p.start[0], p.start[1], p.start[2]);
    CHECK(r != NULL);
    if (!r) return;
    const ladder_record copy = *r;
    vx_chunk *affected[LADDER_MAX_CHUNKS];
    const size_t n = ladder_affected_chunks(&copy, affected);
    CHECK_INT((int)n, chunks);
    for (size_t i = 0; i < n; ++i) for (size_t k = 0; k < i; ++k) CHECK(affected[i] != affected[k]);
    mesh_hashes(with);
    int differ = 0;
    for (int i = 0; i < GRID_AREA; ++i) {
        bool listed = false;
        for (size_t k = 0; k < n; ++k) listed |= affected[k] == &wrld.chunks[i];
        differ += with[i] != empty[i];
        CHECK(listed || with[i] == empty[i]);
    }
    CHECK_INT(differ, changed);
    int c[3];
    ladder_cell(&copy, copy.length - 1, c); // any cell will do
    CHECK(ladder_take(&g, c[0], c[1], c[2])); CHECK_INT(g.ladders, 4); CHECK(ladders_consistent());
    for (int i = 0; i < copy.length; ++i) { ladder_cell(&copy, i, c); CHECK(world_get_block(c[0], c[1], c[2]) == AIR); }
    mesh_hashes(after);
    CHECK(memcmp(after, empty, sizeof after) == 0);
}

// Chunks meet at 63/64 and 127/128.
static void test_chunk_borders(void) {
    // bridges along x, the gap's first and last cell, the row's z, and the chunks to mesh again and those that change
    static const int bridges[][5] = {
        { 61, 66, 100, 2, 2 }, { 60, 67, 100, 2, 2 }, { 57, 64, 100, 2, 2 }, { 63, 64, 100, 2, 2 }, // over the border
        { 56, 63, 100, 2, 1 }, { 64, 71, 100, 2, 1 }, { 70, 75, 100, 1, 1 },                         // up to it, and clear of it
        { 61, 66, 127, 4, 2 }, { 61, 66, 64, 4, 2 },                                                 // along another border too
    };
    for (size_t i = 0; i < sizeof bridges / sizeof *bridges; ++i) for (int along_z = 0; along_z <= 1; ++along_z) {
        const int lo = bridges[i][0], hi = bridges[i][1], z = bridges[i][2];
        reset();
        if (along_z) { air_box(z - 1, 10, lo - 4, z + 1, 14, hi + 4); air_box(z - 1, 5, lo, z + 1, 9, hi); }
        else { air_box(lo - 4, 10, z - 1, hi + 4, 14, z + 1); air_box(lo, 5, z - 1, hi, 9, z + 1); }
        ladder_plan p = along_z ? plan_from(z, 9.501f, lo - 1, 90, 0) : plan_from(lo - 1, 9.501f, z, 0, 0);
        if (along_z) check_plan(p, LADDER_ACROSS, BRIDGE_Z, z, 9, lo, hi - lo + 1);
        else check_plan(p, LADDER_ACROSS, BRIDGE_X, lo, 9, z, hi - lo + 1);
        check_remesh(p, hi - lo + 1, bridges[i][3], bridges[i][4]);
    }
    // a wall ladder: within one chunk, beside one border, and in a corner
    static const int columns[][3] = { { 70, 100, 1 }, { 63, 100, 2 }, { 64, 127, 3 } };
    for (int i = 0; i < 3; ++i) {
        const int x = columns[i][0], z = columns[i][1];
        reset(); air_box(x, 10, z, x + 4, 14, z);
        check_remesh(plan_from(x + 3, 9.501f, z, 180, 0), 5, columns[i][2], 1);
    }
}

// --- Climbing and walking

// Faces along x or z. The probes have no camera_init, so the vector that strafing uses is set here too.
static void face(float yaw) {
    camera.yaw = yaw;
    camera.right = (vec3s){ -sinf(to_radian(yaw)), 0, cosf(to_radian(yaw)) };
}

static void drive(int frames, player_input in, float dt) { for (int i = 0; i < frames; ++i) player_drive(in, dt); }

static const player_input W = { .forward = 1 }, S = { .forward = -1 }, NONE = { 0 };
static const float frame_times[] = { 1 / 10.0f, 1 / 30.0f, 1 / 60.0f, 1 / 80.0f, 1 / 120.0f, 1 / 1000.0f };
#define FRAME_TIMES (int)(sizeof frame_times / sizeof *frame_times)

// A ladder on the wall at x = 9, from the floor of an open room up; the player at its foot, facing it.
static void foot_of_ladder(int length) {
    reset(); air_box(10, 10, 10, 20, 30, 20);
    ladder_plan p = { LADDER_UP, LADDER_NX, { 10, 10, 15 }, length };
    CHECK(ladder_place(&g, &p));
    player_spawn((vec3s){ 10, 9.501f, 15 }); face(180);
}

static void test_blocks_player(void) {
    reset();
    for (int b = AIR; b < BLOCK_COUNT; ++b) {
        world_set_block(10, 10, 10, b);
        CHECK_INT(world_blocks_player(10, 10, 10), block_solid(b) || block_is_bridge(b));
    }
    CHECK(world_blocks_player(-1, 10, 10));
}

static void test_climb_to_ledge(void) {
    for (int t = 0; t < FRAME_TIMES; ++t) {
        const float dt = frame_times[t];
        // a shaft with a ladder against the wall at x=9, which ends at y=13 with a ledge above it
        reset(); air_box(10, 10, 15, 10, 24, 15); air_box(9, 14, 15, 9, 16, 15);
        ladder_plan p = { LADDER_UP, LADDER_NX, { 10, 10, 15 }, 4 }; CHECK(ladder_place(&g, &p));
        player_spawn((vec3s){ 10, 9.501f, 15 }); face(180);
        CHECK(player_on_ladder());
        drive((int)(1 / dt), W, dt);
        CHECK_NEAR(player.position.y, 12.501f, 0.15f); // 3 blocks a second
        const float y = player.position.y;
        drive(30, NONE, dt); CHECK_NEAR(player.position.y, y, 0.0001f); // holds
        drive((int)(5 / dt), W, dt);
        CHECK(player.on_ground); CHECK_NEAR(player.position.y, 13.501f, 0.01f); CHECK(player.position.x < 9.6f); // on the ledge
    }
}

static void test_climb_to_ceiling(void) {
    reset(); air_box(10, 10, 15, 10, 14, 15); // ceiling at y=15
    ladder_plan p = { LADDER_UP, LADDER_NX, { 10, 10, 15 }, 5 }; CHECK(ladder_place(&g, &p));
    player_spawn((vec3s){ 10, 9.501f, 15 }); face(180);
    drive(240, W, 1 / 60.0f);
    const float top = player.position.y;
    for (int i = 0; i < 60; ++i) { drive(1, W, 1 / 60.0f); CHECK_NEAR(player.position.y, top, 0.002f); }
    CHECK(player.position.y + 1.8f <= 14.5f); CHECK(player.position.y > 12.6f);
    drive(60, NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, top, 0.002f);
    // a jump into the ceiling ends there, and the ladder holds again
    drive(1, (player_input){ .jump = true }, 1 / 60.0f); drive(60, NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, top, 0.01f);
    drive(20, S, 1 / 60.0f); CHECK_NEAR(player.position.y, top - 1, 0.02f);
    drive(1, (player_input){ .jump = true }, 1 / 60.0f); drive(60, NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, top, 0.01f);
}

// The wall goes on above the ladder: the player stays at its top, steadily.
static void test_climb_to_top(void) {
    foot_of_ladder(4);
    drive(120, W, 1 / 60.0f); CHECK_NEAR(player.position.y, 13.501f, 0.0001f);
    for (int i = 0; i < 60; ++i) { drive(1, i % 2 ? W : NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, 13.501f, 0.0001f); }
    // a jump from there clears the ladder, and lands back on it
    float apex = 0;
    drive(1, (player_input){ .jump = true }, 1 / 60.0f);
    for (int i = 0; i < 90; ++i) { drive(1, NONE, 1 / 60.0f); apex = fmaxf(apex, player.position.y); }
    CHECK_NEAR(apex, 13.501f + 1.45f, 0.05f); CHECK_NEAR(player.position.y, 13.5f, 0.05f);
    drive(20, S, 1 / 60.0f); CHECK_NEAR(player.position.y, 12.5f, 0.07f);
}

static void test_climb_down(void) {
    for (int t = 0; t < FRAME_TIMES; ++t) {
        const float dt = frame_times[t];
        foot_of_ladder(8);
        drive((int)(1.5f / dt), W, dt); CHECK(player.position.y > 13.5f);
        const float x = player.position.x;
        float y = player.position.y;
        int frames = 0;
        for (; !player.on_ground && frames < 3 / dt; ++frames) {
            drive(1, S, dt);
            CHECK_NEAR(player.position.x, x, 0.0001f); CHECK(player.position.y < y); CHECK(y - player.position.y < 3 * dt + 0.001f);
            y = player.position.y;
        }
        CHECK(player.on_ground); CHECK_NEAR(player.position.y, 9.501f, 0.0015f); CHECK_NEAR(frames * dt, 1.5f, 0.15f);
        // on the ground it walks away, without leaving the ground
        for (int i = 0; i < 1 / dt; ++i) { drive(1, S, dt); CHECK(player.on_ground); CHECK_NEAR(player.position.y, 9.501f, 0.0015f); }
        CHECK(player.position.x > 13.5f); CHECK(!player_on_ladder());
    }
}

// Backwards over a ledge with a ladder hanging from it, facing the ledge.
static void test_back_onto_ladder(void) {
    for (int t = 0; t < FRAME_TIMES; ++t) for (int k = 0; k < 8; ++k) {
        const float dt = frame_times[t];
        reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 5, 10, 18, 9, 20);
        ladder_plan p = { LADDER_DOWN, LADDER_NX, { 13, 5, 15 }, 5 }; CHECK(ladder_place(&g, &p));
        player_spawn((vec3s){ 11.6f + k * 0.07f, 9.501f, 15 }); face(180);
        bool stepped_off = false;
        for (int i = 0; i < 4 / dt && !(stepped_off && player.on_ground); ++i) {
            const float y = player.position.y;
            drive(1, S, dt);
            stepped_off |= !player.on_ground;
            CHECK(y - player.position.y < 3 * dt + 0.001f); CHECK(player.position.x < 13.5f);
        }
        CHECK(stepped_off); CHECK(player.on_ground); CHECK_NEAR(player.position.y, 4.501f, 0.0015f);
        // and up again
        drive((int)(3 / dt), W, dt); CHECK(player.on_ground); CHECK_NEAR(player.position.y, 9.501f, 0.0015f); CHECK(player.position.x < 12.5f);
    }
}

static float jump_apex(int frames_held) {
    const float from = player.position.y;
    float apex = from;
    for (int i = 0; i < 60; ++i) {
        drive(1, (player_input){ .jump = i < frames_held }, 1 / 60.0f);
        apex = fmaxf(apex, player.position.y);
    }
    return apex - from;
}

static void test_jump(void) {
    foot_of_ladder(8);
    player_spawn((vec3s){ 15, 9.501f, 15 }); drive(1, NONE, 1 / 60.0f);
    const float normal = jump_apex(1);
    CHECK_NEAR(normal, 1.45f, 0.05f);

    // from the middle of a ladder, and from the ground at its foot; Space held on the way up adds nothing
    for (int held = 1; held <= 10; held += 9) for (int climbed = 0; climbed <= 40; climbed += 40) {
        foot_of_ladder(8);
        drive(climbed, W, 1 / 60.0f);
        const float from = player.position.y, apex = jump_apex(held);
        CHECK_NEAR(apex, normal, 0.001f);
        CHECK_NEAR(player.position.y, from + apex, 0.01f); // caught as soon as it fell
        const float y = player.position.y;
        drive(30, NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, y, 0.0001f);
        drive(20, W, 1 / 60.0f); CHECK_NEAR(player.position.y, y + 1, 0.02f);
    }

    // strafing or backing away leaves the ladder, and back at its foot it holds again
    static const player_input away[] = { { .strafe = 1, .jump = true }, { .strafe = -1, .jump = true }, { .forward = -1, .jump = true } };
    for (int i = 0; i < 3; ++i) {
        foot_of_ladder(8);
        drive(40, W, 1 / 60.0f);
        const vec3s from = player.position;
        player_input in = away[i];
        drive(1, in, 1 / 60.0f); in.jump = false; drive(10, in, 1 / 60.0f);
        CHECK(player.position.y > from.y + 1);
        CHECK(hypotf(player.position.x - from.x, player.position.z - from.z) > 0.7f);
        drive(60, in, 1 / 60.0f);
        CHECK(player.on_ground); CHECK(!player_on_ladder()); CHECK_NEAR(player.position.y, 9.501f, 0.0015f);
        player_spawn((vec3s){ 12, 9.501f, 15 }); drive(90, W, 1 / 60.0f); CHECK(player.position.y > 11.5f);
    }
}

// Leaving the cells ends the jump's freedom: a facing ladder holds at once, though the player is still rising.
static void test_jump_to_facing_ladder(void) {
    reset(); air_box(10, 10, 15, 12, 30, 15);
    ladder_plan p = { LADDER_UP, LADDER_NX, { 10, 10, 15 }, 8 }, q = { LADDER_UP, LADDER_PX, { 12, 10, 15 }, 8 };
    CHECK(ladder_place(&g, &p)); CHECK(ladder_place(&g, &q));
    player_spawn((vec3s){ 10.3f, 12, 15 }); face(0);
    drive(1, (player_input){ .forward = 1, .jump = true }, 1 / 60.0f);
    int frames = 1;
    for (; player.position.x < 11.21f && frames < 60; ++frames) drive(1, W, 1 / 60.0f);
    CHECK(frames < 17); CHECK(player_on_ladder()); // the apex comes after 19
    drive(1, NONE, 1 / 60.0f);
    const float y = player.position.y;
    CHECK(y > 13); CHECK(y < 12 + 1.4f);
    drive(30, NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, y, 0.0001f);
}

// Through the keyboard: Space held on a ladder jumps once, or it would climb faster than W. On the ground it keeps jumping.
static void test_space_held(void) {
    bool *keys = (bool *)SDL_GetKeyboardState(NULL); // the stub's own array
    menu.open = MENU_NONE;
    for (int climbed = 0; climbed <= 40; climbed += 40) {
        foot_of_ladder(8);
        player_update(1 / 60.0f);
        drive(climbed, W, 1 / 60.0f);
        for (int press = 0; press < 2; ++press) {
            const float from = player.position.y;
            keys[SDL_SCANCODE_SPACE] = true;
            for (int i = 0; i < 120; ++i) player_update(1 / 60.0f);
            CHECK_NEAR(player.position.y, from + 1.43f, 0.02f);
            keys[SDL_SCANCODE_SPACE] = false;
            player_update(1 / 60.0f);
        }
    }
    player_spawn((vec3s){ 15, 9.501f, 15 }); player_update(1 / 60.0f);
    keys[SDL_SCANCODE_SPACE] = true;
    int jumps = 0;
    for (int i = 0; i < 120; ++i) {
        const bool grounded = player.on_ground;
        player_update(1 / 60.0f);
        jumps += grounded && !player.on_ground;
    }
    CHECK_INT(jumps, 4); // each takes 39 frames
    keys[SDL_SCANCODE_SPACE] = false;
}

// Two ladders end to end climb like one, up and down.
static void test_climb_through_joint(void) {
    for (int t = 0; t < FRAME_TIMES; ++t) {
        const float dt = frame_times[t];
        foot_of_ladder(4);
        ladder_plan upper = { LADDER_UP, LADDER_NX, { 10, 14, 15 }, 4 }; CHECK(ladder_place(&g, &upper));
        CHECK_INT((int)placed_ladders.count, 2);
        drive(1, NONE, dt);
        for (int way = 1; way >= -1; way -= 2) for (int i = 0; i < (int)(2.5f / dt); ++i) {
            const float y = player.position.y;
            drive(1, way > 0 ? W : S, dt);
            CHECK_NEAR(player.position.y - y, way * 3 * dt, 0.002f);
        }
        CHECK_NEAR(player.position.y, 9.501f, 0.01f);
    }
}

// A hole one cell wide with a ladder up to the floor: walking or strafing over it stays level.
static void test_cross_flush_top(void) {
    for (int t = 0; t < FRAME_TIMES; ++t) for (int strafe = 0; strafe <= 1; ++strafe) for (int wall = LADDER_PX; wall <= LADDER_NZ; ++wall) {
        const float dt = frame_times[t];
        reset(); air_box(10, 10, 10, 20, 20, 20); air_box(13, 5, 15, 13, 9, 15);
        ladder_plan p = { LADDER_DOWN, wall, { 13, 5, 15 }, 5 }; CHECK(ladder_place(&g, &p));
        player_spawn((vec3s){ 11, 9.501f, 15 }); face(strafe ? -90 : 0);
        bool over = false;
        for (int i = 0; i < (int)(1 / dt); ++i) {
            drive(1, strafe ? (player_input){ .strafe = 1 } : W, dt);
            CHECK_NEAR(player.position.y, 9.501f, 0.0015f);
            over |= player_on_ladder();
        }
        CHECK(over || dt > 0.05f); CHECK(player.position.x > 14.9f); CHECK_NEAR(player.position.z, 15, 0.001f); CHECK(player.on_ground);
    }
}

static void test_step_off(void) {
    foot_of_ladder(8);
    drive(40, W, 1 / 60.0f); CHECK(player.position.y > 11);
    drive(60, (player_input){ .strafe = 1 }, 1 / 60.0f);
    CHECK(player.on_ground); CHECK(!player_on_ladder()); CHECK(player.position.z < 14);
    // S and a strafe together: down and to the side, not away from the wall
    foot_of_ladder(8);
    drive(40, W, 1 / 60.0f);
    const vec3s from = player.position;
    drive(5, (player_input){ .forward = -1, .strafe = 1 }, 1 / 60.0f);
    CHECK_NEAR(player.position.x, from.x, 0.0001f); CHECK(player.position.y < from.y - 0.2f); CHECK(player.position.z < from.z - 0.3f);
}

// The ground under the ladder is gone: S climbs off the bottom and falls, without hanging there.
static void test_off_the_bottom(void) {
    foot_of_ladder(4); air_box(10, 4, 10, 20, 9, 20);
    drive(30, NONE, 1 / 60.0f); CHECK_NEAR(player.position.y, 9.501f, 0.0001f);
    drive(120, S, 1 / 60.0f);
    CHECK(player.on_ground); CHECK_NEAR(player.position.y, 3.501f, 0.0015f);
}

static void test_bridge(void) {
    reset(); air_box(10, 10, 10, 20, 14, 20); air_box(13, 4, 10, 16, 9, 20);
    ladder_plan b = { LADDER_ACROSS, BRIDGE_X, { 13, 9, 15 }, 4 }; CHECK(ladder_place(&g, &b));
    player_spawn((vec3s){ 11, 9.501f, 15 }); face(0);
    for (int i = 0; i < 180; ++i) { drive(1, W, 1 / 60.0f); CHECK(player.position.y > 9.49f); CHECK(player.on_ground); }
    CHECK(player.position.x > 17.0f); CHECK(!player_on_ladder());
    // underneath there is room to walk, and a jump ends at the bridge
    player_spawn((vec3s){ 14, 3.501f, 12 }); face(90);
    drive(90, W, 1 / 60.0f); CHECK(player.position.z > 17); CHECK_NEAR(player.position.y, 3.501f, 0.0015f);
    player_spawn((vec3s){ 14, 6.4f, 15 }); player.velocity.y = 9;
    for (int i = 0; i < 60; ++i) { player_physics(1 / 60.0f); CHECK(player.position.y + 1.8f <= 8.5f); }
}

int main(void) {
    test_types();
    test_up();
    test_up_past_objects();
    test_across();
    test_across_footing();
    test_down();
    test_stacking();
    test_stock();
    test_consistency();
    test_random_cave();
    test_chunk_borders();
    test_blocks_player();
    test_climb_to_ledge();
    test_climb_to_ceiling();
    test_climb_to_top();
    test_climb_down();
    test_back_onto_ladder();
    test_jump();
    test_jump_to_facing_ladder();
    test_space_held();
    test_climb_through_joint();
    test_cross_flush_top();
    test_step_off();
    test_off_the_bottom();
    test_bridge();
    PROBE_END();
}
