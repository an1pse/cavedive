#include <stdlib.h>
#include "probe.h"

static voxel_hit hit_at(int x, int y, int z, int nx, int ny, int nz) {
    return (voxel_hit){ .hit = true, .block = { x, y, z }, .normal = { nx, ny, nz } };
}

// Calls dig_step until something breaks; returns the number of steps taken, or 0 if nothing did.
static int steps_to_break(dig_state *d, game_state *g, const voxel_hit *h, int max_steps) {
    for (int i = 1; i <= max_steps; ++i)
        if (dig_step(d, g, h, true, 0.1f) == DIG_BROKE) return i;
    return 0;
}

// Every cache entry has its own CACHE block and units, and every CACHE block has an entry.
static void check_caches_match_blocks(void) {
    size_t blocks = 0;
    for (int i = 0; i < GRID_AREA; ++i)
        for (int b = 0; b < CHUNK_VOLUME; ++b) blocks += wrld.chunks[i].blocks[b] == CACHE;
    CHECK_INT(blocks, caches.count);
    for (size_t i = 0; i < caches.count; ++i) {
        const int *p = caches.items[i].pos;
        CHECK(world_get_block(p[0], p[1], p[2]) == CACHE);
        CHECK(caches.items[i].units > 0);
        for (size_t j = 0; j < i; ++j) {
            const int *q = caches.items[j].pos;
            CHECK(p[0] != q[0] || p[1] != q[1] || p[2] != q[2]);
        }
    }
}

static int cached_units(void) {
    int sum = 0;
    for (size_t i = 0; i < caches.count; ++i) sum += caches.items[i].units;
    return sum;
}

// A refused placement changes neither the stock nor the target cell.
static void check_refused(game_state *g, voxel_hit h) {
    int x = h.block[0] + h.normal[0], y = h.block[1] + h.normal[1], z = h.block[2] + h.normal[2];
    int lamps = g->lamps;
    block_type before = world_get_block(x, y, z);
    CHECK(!place_lamp(g, &h));
    CHECK_INT(g->lamps, lamps);
    CHECK_INT(world_get_block(x, y, z), before);
}

static void test_rock(game_state *g) {
    dig_state d = {0};
    world_set_block(10, 60, 10, SOFT); voxel_hit h = hit_at(10, 60, 10, 0, 1, 0);
    int soft_at = 0;
    for (int i = 1; i <= 11 && !soft_at; ++i) {
        dig_result r = dig_step(&d, g, &h, true, 0.1f);
        if (r == DIG_BROKE) soft_at = i; else CHECK(r == DIG_PROGRESS);
    }
    CHECK(soft_at == 10 || soft_at == 11); CHECK(world_get_block(10, 60, 10) == AIR);
    CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE); // the hit is stale: that cell is air now
    CHECK_NEAR(d.progress, 0, 0); CHECK_INT(g->carried, 0);

    // Letting go starts over.
    world_set_block(11, 60, 10, SOFT); h = hit_at(11, 60, 10, 0, 1, 0); d = (dig_state){0};
    for (int i = 0; i < 5; ++i) dig_step(&d, g, &h, true, 0.1f);
    CHECK_NEAR(d.progress, 0.5f, 1e-4);
    CHECK(dig_step(&d, g, &h, false, 0.1f) == DIG_NONE); CHECK_NEAR(d.progress, 0, 0);
    for (int i = 0; i < 6; ++i) CHECK(dig_step(&d, g, &h, true, 0.1f) != DIG_BROKE);

    // So does looking at another block, or at nothing.
    world_set_block(16, 60, 10, SOFT);
    voxel_hit other = hit_at(16, 60, 10, 0, 1, 0), miss = {0};
    CHECK(dig_step(&d, g, &other, true, 0.1f) == DIG_PROGRESS); CHECK_NEAR(d.progress, 0.1f, 1e-4);
    CHECK(dig_step(&d, g, &miss, true, 0.1f) == DIG_NONE); CHECK_NEAR(d.progress, 0, 0);

    // Tier gate: the starting drill can't dig stone; the better drill takes 2.0 / 1.6 = 1.25 s.
    h = hit_at(12, 30, 10, 0, 1, 0); d = (dig_state){0};
    for (int i = 0; i < 50; ++i) CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE);
    CHECK_NEAR(d.progress, 0, 0);
    g->tool_tier = 1; d = (dig_state){0};
    int broke_at = steps_to_break(&d, g, &h, 20);
    CHECK(broke_at == 13 || broke_at == 14);
    world_set_block(17, 30, 10, HARD); h = hit_at(17, 30, 10, 0, 1, 0);
    CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE);
    g->tool_tier = 2; // 3.5 / 2.4 = 1.46 s
    broke_at = steps_to_break(&d, g, &h, 20);
    CHECK(broke_at == 15 || broke_at == 16);

    // Boundary rock and the machine never break, whatever the tool.
    for (block_type b = BOUNDARY; b < BLOCK_COUNT; ++b) {
        if (b != BOUNDARY && !block_is_machine(b)) continue;
        world_set_block(13, 30, 10, b); h = hit_at(13, 30, 10, 0, 1, 0); d = (dig_state){0};
        for (int i = 0; i < 100; ++i) CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE);
        CHECK(world_get_block(13, 30, 10) == b);
    }
    g->tool_tier = 0;
}

// The kind of agate decides the tool and the time, wherever the block is.
static void test_agate(game_state *g) {
    static const block_type kinds[3] = { AGATE_SOFT, AGATE_STONE, AGATE_HARD };
    static const float hardness[3] = { 1.0f, 2.0f, 3.5f }; // the same as the rock of that tier
    static const int heights[3] = { 60, 30, 5 };           // soft, stone and hard country
    for (int kind = 0; kind < 3; ++kind) for (int i = 0; i < 3; ++i) {
        int y = heights[i];
        voxel_hit h = hit_at(14, y, 10, 0, 1, 0);
        world_set_block(14, y, 10, kinds[kind]);
        CHECK_INT(dig_required_tier(14, y, 10), kind); CHECK_NEAR(dig_hardness(14, y, 10), hardness[kind], 1e-6);
        for (g->tool_tier = 0; g->tool_tier < kind; ++g->tool_tier) { // every tool too weak for it
            dig_state d = {0};
            for (int s = 0; s < 50; ++s) CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE);
            CHECK_NEAR(d.progress, 0, 0); CHECK(world_get_block(14, y, 10) == kinds[kind]);
        }

        // A full pack stops all three kinds, exactly full or over capacity.
        dig_state d = {0};
        for (int over = 0; over < 2; ++over) {
            g->carried = game_capacity(g) + over;
            for (int s = 0; s < 20; ++s) CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE);
        }
        CHECK(world_get_block(14, y, 10) == kinds[kind]);

        g->carried = 0;
        int steps = (int)ceilf(hardness[kind] / game_tool_speed(g) / 0.1f);
        int broke_at = steps_to_break(&d, g, &h, 40);
        CHECK(broke_at == steps || broke_at == steps + 1); // rounding may cost one more
        CHECK_INT(g->carried, 1); CHECK(world_get_block(14, y, 10) == AIR);
        CHECK_NEAR(dig_hardness(14, y, 10), -1, 0);
    }
    g->tool_tier = 0;

    // A full pack doesn't stop plain rock.
    g->carried = game_capacity(g);
    world_set_block(18, 60, 10, SOFT); voxel_hit h = hit_at(18, 60, 10, 0, 1, 0);
    dig_state d = {0};
    CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_PROGRESS);
    g->carried = 0;
}

static void test_lamps(game_state *g) {
    g->lamps = 1; world_set_block(20, 30, 10, AIR); world_set_block(21, 30, 10, AIR);
    light_block_changed(21, 30, 10);
    voxel_hit h = hit_at(20, 29, 10, 0, 1, 0); // floor below, place on top
    CHECK(place_lamp(g, &h)); CHECK_INT(g->lamps, 0); CHECK(world_get_block(20, 30, 10) == LAMP);
    CHECK_INT(light_get(LIGHT_FIXED, 20, 30, 10), 14); CHECK_INT(light_get(LIGHT_FIXED, 21, 30, 10), 13);

    // Digging rock beside a lamp lets its light in.
    dig_state d = {0};
    world_set_block(19, 30, 10, SOFT); h = hit_at(19, 30, 10, 1, 0, 0);
    CHECK_INT(light_get(LIGHT_FIXED, 19, 30, 10), 0);
    CHECK(steps_to_break(&d, g, &h, 12) > 0);
    CHECK_INT(light_get(LIGHT_FIXED, 19, 30, 10), 13);

    h = hit_at(20, 30, 10, 0, 1, 0);
    CHECK(steps_to_break(&d, g, &h, 3) > 0);
    CHECK_INT(g->lamps, 1); CHECK(world_get_block(20, 30, 10) == AIR);
    CHECK_INT(light_get(LIGHT_FIXED, 21, 30, 10), 0);
}

static void test_refused_placements(game_state *g) {
    voxel_hit floor = hit_at(20, 29, 10, 0, 1, 0); // the air cell above it took a lamp before
    g->lamps = 0; check_refused(g, floor);
    g->lamps = 3;
    check_refused(g, hit_at(20, 30, 10, 0, 0, 0));  // no face, and the cell itself is air
    check_refused(g, hit_at(60, 30, 10, 0, 1, 0));  // solid rock
    check_refused(g, hit_at(511, 30, 10, 1, 0, 0)); // outside the world
    check_refused(g, hit_at(20, 63, 10, 0, 1, 0));
    check_refused(g, (voxel_hit){0});
    CHECK(place_lamp(g, &floor));
    check_refused(g, floor); // now onto a lamp

    world_set_block(40, 30, 10, AIR); world_set_block(40, 31, 10, AIR);
    player_spawn((vec3s){ 40, 29.501f, 10 });
    voxel_hit under = hit_at(40, 29, 10, 0, 1, 0);
    check_refused(g, under);
    // The debug stone follows the same rules.
    CHECK(!place_block(&under, STONE)); CHECK(world_get_block(40, 30, 10) == AIR);
    CHECK(!place_block(&floor, STONE)); CHECK(world_get_block(20, 30, 10) == LAMP);
    player_spawn((vec3s){ 400, 30, 400 });
    CHECK(place_block(&under, STONE)); CHECK(world_get_block(40, 30, 10) == STONE);
    CHECK_INT(g->lamps, 2);
}

static void test_caches(game_state *g) {
    int at[3];
    world_set_block(30, 30, 10, AIR); CHECK(cache_drop(30, 30, 10, 5, at));
    CHECK_INT(at[0], 30); CHECK_INT(at[1], 30); CHECK_INT(at[2], 10);
    CHECK(world_get_block(30, 30, 10) == CACHE);
    check_caches_match_blocks();
    CHECK_INT(caches.items[caches.count - 1].specters, 0); // none are left in a zeroed game

    // Partly taken: full at 10, and 2 units stay behind.
    g->carried = 7; voxel_hit h = hit_at(30, 30, 10, 0, 1, 0); dig_state d = {0};
    dig_result r = DIG_NONE;
    for (int i = 0; i < 5 && g->carried == 7; ++i) r = dig_step(&d, g, &h, true, 0.1f);
    CHECK(r == DIG_PROGRESS); CHECK_NEAR(d.progress, 0, 0);
    CHECK(dig_step(&d, g, &h, true, 0.1f) == DIG_NONE); // the pack is full now
    CHECK_INT(g->carried, 10); CHECK(world_get_block(30, 30, 10) == CACHE);
    CHECK_INT(caches.items[caches.count - 1].units, 2);
    check_caches_match_blocks();

    // Two drops at one spot: the second goes next to the first.
    world_set_block(30, 31, 10, AIR);
    CHECK(cache_drop(30, 30, 10, 4, at)); CHECK_INT(at[1], 31);
    CHECK_INT(caches.count, 2); CHECK_INT(cached_units(), 6);
    check_caches_match_blocks();
    CHECK(!cache_drop(30, 30, 10, 4, at)); // no air left in range
    CHECK_INT(at[1], 31); CHECK_INT(cached_units(), 6);

    // Empty the older entry first, then the other.
    g->carried = 0; d = (dig_state){0};
    CHECK(steps_to_break(&d, g, &h, 5) > 0);
    CHECK_INT(g->carried, 2); CHECK(world_get_block(30, 30, 10) == AIR);
    check_caches_match_blocks();
    h = hit_at(30, 31, 10, 0, 1, 0);
    CHECK(steps_to_break(&d, g, &h, 5) > 0);
    CHECK_INT(g->carried, 6); CHECK_INT(caches.count, 0);
    check_caches_match_blocks();
    CHECK_INT(cache_take(30, 31, 10, 5), 0);

    CHECK(!cache_drop(30, 30, 10, 0, at)); CHECK(!cache_drop(30, 30, 10, -1, at));
    CHECK(world_get_block(30, 30, 10) == AIR);

    // Never onto a lamp, only next to it.
    world_set_block(50, 30, 10, LAMP); world_set_block(50, 31, 10, AIR); world_set_block(52, 30, 10, AIR);
    CHECK(cache_drop(50, 30, 10, 3, at));
    CHECK(world_get_block(50, 30, 10) == LAMP); CHECK_INT(light_get(LIGHT_FIXED, 50, 30, 10), 14);
    CHECK_INT(at[0], 50); CHECK_INT(at[1], 31); CHECK_INT(at[2], 10);
    CHECK(world_get_block(50, 31, 10) == CACHE);

    // Cells outside the world read as AIR but can't hold a cache.
    CHECK(!cache_drop(0, 30, 10, 3, at)); CHECK(!cache_drop(511, 63, 511, 3, at));
    world_set_block(2, 30, 10, AIR);
    CHECK(cache_drop(0, 30, 10, 3, at)); CHECK_INT(at[0], 2);
    check_caches_match_blocks();

    // A cache gathers by the stake it was dropped at, as long as any specter is left.
    game.specters_left = 1; game.stake = 50;
    world_set_block(60, 30, 10, AIR); CHECK(cache_drop(60, 30, 10, 3, at));
    CHECK_INT(caches.items[caches.count - 1].specters, 3);
    game.specters_left = 0;
    world_set_block(62, 30, 10, AIR); CHECK(cache_drop(62, 30, 10, 3, at));
    CHECK_INT(caches.items[caches.count - 1].specters, 0);
    game.stake = 0;
}

static void test_spawn_floor(void) {
    int at[3] = { -1, -1, -1 };
    size_t edits = world_edits.count;
    static const block_type kept[] = { SOFT, STONE, AGATE_SOFT, LAMP, CACHE };
    for (int i = 0; i < 5; ++i) {
        world_write_block(256, 44, 256, kept[i]);
        CHECK(!spawn_floor_mend(at)); CHECK_INT(at[1], -1);
        CHECK_INT(world_get_block(256, 44, 256), kept[i]);
    }
    CHECK_INT(world_edits.count, edits);

    // A shaft under the spawn, lit by a lamp at its bottom.
    for (int y = 42; y <= 47; ++y) { world_set_block(256, y, 256, AIR); light_block_changed(256, y, 256); }
    world_set_block(256, 42, 256, LAMP); light_block_changed(256, 42, 256);
    CHECK_INT(light_get(LIGHT_FIXED, 256, 45, 256), 11);
    edits = world_edits.count;
    CHECK(spawn_floor_mend(at)); CHECK_INT(at[0], 256); CHECK_INT(at[1], 44); CHECK_INT(at[2], 256);
    CHECK_INT(world_get_block(256, 44, 256), SOFT); CHECK_INT(world_get_block(256, 43, 256), AIR);
    CHECK_INT(world_edits.count, edits + 1);
    CHECK_INT(light_get(LIGHT_FIXED, 256, 44, 256), 0); CHECK_INT(light_get(LIGHT_FIXED, 256, 45, 256), 0);
    player_spawn(world_spawn_point());
    for (int i = 0; i < 30; ++i) player_physics(1 / 60.0f);
    CHECK(player.on_ground); CHECK_NEAR(player.position.y, 44.501f, 1e-3);
    CHECK(!spawn_floor_mend(at));
    player_spawn((vec3s){ 400, 30, 400 });
}

static void test_loss(void) {
    game_state g; game_new(&g);
    int changed[2][3];
    const size_t before = caches.count;

    // Fallen in the spawn point's missing floor: the floor comes back first, and the cache goes beside it.
    world_write_block(256, 44, 256, AIR); world_write_block(256, 45, 256, AIR);
    g.credits = 100; g.carried = 7;
    CHECK_INT(loss_settle(&g, (int[3]){ 256, 44, 256 }, changed), 2);
    CHECK_INT(changed[0][1], 44); CHECK_INT(world_get_block(256, 44, 256), SOFT);
    CHECK_INT(world_get_block(changed[1][0], changed[1][1], changed[1][2]), CACHE);
    CHECK_INT(caches.count, before + 1); CHECK_INT(caches.items[before].units, 7);
    CHECK_INT(g.carried, 0); CHECK_INT(g.credits, 75);

    // With the floor there, only the cache changes a cell.
    world_write_block(120, 30, 120, AIR); g.carried = 3;
    CHECK_INT(loss_settle(&g, (int[3]){ 120, 30, 120 }, changed), 1);
    CHECK_INT(changed[0][0], 120); CHECK_INT(world_get_block(120, 30, 120), CACHE); CHECK_INT(g.carried, 0);

    // No air for a cache: the player keeps the mineral. The fee is still taken.
    g.carried = 4; g.credits = 100;
    CHECK_INT(loss_settle(&g, (int[3]){ 140, 30, 140 }, changed), 0);
    CHECK_INT(g.carried, 4); CHECK_INT(g.credits, 75); CHECK_INT(caches.count, before + 2); CHECK(game_valid(&g));

    // Nothing carried, no cache.
    world_write_block(140, 30, 140, AIR); g.carried = 0;
    CHECK_INT(loss_settle(&g, (int[3]){ 140, 30, 140 }, changed), 0);
    CHECK_INT(g.carried, 0); CHECK_INT(caches.count, before + 2);
}

// What the crosshair says, and that it agrees with what dig_step then does.
static void check_crosshair(game_state g, voxel_hit h, crosshair_kind want) {
    CHECK_INT(dig_crosshair(&g, &h, true), want);
    CHECK_INT(dig_crosshair(&g, &h, false), CROSSHAIR_IDLE);
    dig_state d = {0};
    CHECK_INT(dig_step(&d, &g, &h, true, 0.001f), want == CROSSHAIR_DIGGING ? DIG_PROGRESS : DIG_NONE);
}

static void test_crosshair(void) {
    const voxel_hit rock = hit_at(70, 60, 10, 0, 1, 0), deep = hit_at(70, 30, 10, 0, 1, 0);
    game_state g; game_new(&g); game_select(&g, HELD_TOOL);
    check_crosshair(g, (voxel_hit){0}, CROSSHAIR_IDLE);

    world_set_block(70, 60, 10, SOFT); check_crosshair(g, rock, CROSSHAIR_DIGGING);
    world_set_block(70, 60, 10, STONE); check_crosshair(g, rock, CROSSHAIR_BLOCKED);
    g.tool_tier = 1; check_crosshair(g, rock, CROSSHAIR_DIGGING);
    world_set_block(70, 60, 10, HARD); check_crosshair(g, rock, CROSSHAIR_BLOCKED);
    g.tool_tier = 2; check_crosshair(g, rock, CROSSHAIR_DIGGING);
    for (block_type b = BOUNDARY; b < BLOCK_COUNT; ++b) {
        if (b != BOUNDARY && !block_is_machine(b)) continue;
        world_set_block(70, 60, 10, b); check_crosshair(g, rock, CROSSHAIR_BLOCKED);
    }

    // Agate needs the tool of the rock it shows, at any depth.
    for (g.tool_tier = 0; g.tool_tier < TOOL_TIERS; ++g.tool_tier) {
        world_set_block(70, 60, 10, AGATE_STONE); check_crosshair(g, rock, g.tool_tier >= 1 ? CROSSHAIR_DIGGING : CROSSHAIR_BLOCKED);
        world_set_block(70, 60, 10, AGATE_HARD); check_crosshair(g, rock, g.tool_tier >= 2 ? CROSSHAIR_DIGGING : CROSSHAIR_BLOCKED);
        world_set_block(70, 30, 10, AGATE_SOFT); check_crosshair(g, deep, CROSSHAIR_DIGGING);
    }

    // A full pack stops agate and caches, and nothing else.
    g.tool_tier = 2;
    static const block_type kinds[] = { AGATE_SOFT, AGATE_STONE, AGATE_HARD, CACHE, SOFT, LAMP };
    for (int i = 0; i < 6; ++i) {
        world_set_block(70, 60, 10, kinds[i]);
        g.carried = game_capacity(&g) - 1; check_crosshair(g, rock, CROSSHAIR_DIGGING);
        g.carried = game_capacity(&g); check_crosshair(g, rock, i < 4 ? CROSSHAIR_BLOCKED : CROSSHAIR_DIGGING);
    }
}

// A lamp, ladder or beacon in hand digs only placed lamps, ladders and beacons, whatever the tool, and the crosshair never turns red.
static void test_object_in_hand(void) {
    const voxel_hit h = hit_at(60, 60, 10, 0, 1, 0);
    for (held_item held = HELD_LAMP; held <= HELD_BEACON; ++held) for (int tool = 0; tool < TOOL_TIERS; ++tool)
        for (block_type b = SOFT; b < BLOCK_COUNT; ++b) {
            game_state g; game_new(&g); g.tool_tier = tool; g.ladders = 1; g.beacons = 1; game_select(&g, held);
            const bool object = b == LAMP || b == BEACON || block_is_ladder(b);
            world_set_block(60, 60, 10, b);
            check_crosshair(g, h, object ? CROSSHAIR_DIGGING : CROSSHAIR_IDLE);
            if (object) continue;
            dig_state d = {0};
            for (int i = 0; i < 40; ++i) CHECK(dig_step(&d, &g, &h, true, 0.1f) == DIG_NONE);
            CHECK_NEAR(d.progress, 0, 0); CHECK(!d.active);
            CHECK_INT(world_get_block(60, 60, 10), b);
        }

    // Picking one up adds it to the stock and keeps the lamp in hand, with a full pack too.
    game_state g; game_new(&g); g.carried = game_capacity(&g);
    world_set_block(60, 60, 10, LAMP); light_block_changed(60, 60, 10);
    dig_state d = {0};
    CHECK(steps_to_break(&d, &g, &h, 3) > 0);
    CHECK_INT(g.lamps, 2); CHECK(g.held == HELD_LAMP); CHECK(world_get_block(60, 60, 10) == AIR);
}

// Digging any cell of a ladder returns the whole of it, whatever is in hand and however full the pack.
static void test_ladders(void) {
    static const held_item hands[] = { HELD_TOOL, HELD_LAMP, HELD_LADDER };
    for (int y = 11; y <= 13; ++y) { world_set_block(71, y, 11, AIR); light_block_changed(71, y, 11); }
    for (int i = 0; i < 3; ++i) {
        game_state g; game_new(&g); g.ladders = 2; g.carried = game_capacity(&g);
        const ladder_plan plan = { LADDER_UP, LADDER_NX, { 71, 11, 11 }, 3 };
        CHECK(ladder_place(&g, &plan)); CHECK_INT(g.ladders, 1);
        CHECK_NEAR(dig_hardness(71, 12, 11), 0.2f, 1e-6); CHECK_INT(dig_required_tier(71, 12, 11), 0);
        game_select(&g, hands[i]);
        const voxel_hit h = hit_at(71, 11 + i, 11, 1, 0, 0);
        dig_state d = {0};
        int steps = steps_to_break(&d, &g, &h, 5); CHECK(steps >= 2 && steps <= 3);
        CHECK_INT(g.ladders, 2); CHECK(g.held == hands[i]); CHECK_INT((int)placed_ladders.count, 0);
        for (int y = 11; y <= 13; ++y) CHECK(world_get_block(71, y, 11) == AIR);
    }
}

// On a ladder, the look meets the panel from inside the cell, and the cell in front of that face is behind the player.
static void test_lamp_against_ladder(void) {
    const vec3s before = player.position;
    game_state g;
    game_new(&g);
    world_fill(STONE);
    for (int x = 46; x <= 50; ++x) for (int y = 30; y <= 34; ++y) world_set_block(x, y, 10, AIR);
    for (int y = 30; y <= 33; ++y) world_set_block(50, y, 10, LADDER_PX);

    const vec3s wall = { 1, 0, 0 };
    player_spawn((vec3s){ 50, 30.5f, 10 }); // climbing: the eye is in the cell at height 32
    voxel_hit h = world_raycast((vec3s){ 50, 32.12f, 10 }, wall, REACH);
    CHECK_INT(h.block[0], 50); CHECK_INT(h.block[1], 32); CHECK_INT(h.normal[0], -1);
    check_refused(&g, h);
    CHECK_INT(g.lamps, 1); CHECK(g.held == HELD_LAMP);
    CHECK(!place_block(&h, STONE));

    player_spawn((vec3s){ 47, 30.5f, 10 }); // standing back
    h = world_raycast((vec3s){ 47, 32.12f, 10 }, wall, REACH);
    CHECK_INT(h.block[0], 50);
    CHECK(place_lamp(&g, &h)); CHECK(world_get_block(49, 32, 10) == LAMP);

    // Only ladders refuse: standing in a lamp's cell, a lamp still goes against it.
    g.lamps = 1;
    world_set_block(49, 32, 10, AIR);
    world_set_block(50, 32, 10, LAMP);
    player_spawn((vec3s){ 50, 30.5f, 10 });
    h = hit_at(50, 32, 10, -1, 0, 0);
    CHECK(place_lamp(&g, &h)); CHECK(world_get_block(49, 32, 10) == LAMP);

    world_fill(STONE);
    light_rebuild_all();
    player_spawn(before);
}

static void test_last_lamp(void) {
    const voxel_hit floor = hit_at(61, 29, 10, 0, 1, 0), lamp = hit_at(61, 30, 10, 0, 1, 0);
    world_set_block(61, 30, 10, AIR);
    for (int lantern = 0; lantern < 2; ++lantern) {
        game_state g; game_new(&g);
        g.has_lantern = lantern; g.fuel = game_fuel_max(&g);
        CHECK(place_lamp(&g, &floor)); CHECK_INT(g.lamps, 0); CHECK(g.held == HELD_TOOL);
        CHECK_INT(game_light_level(&g), lantern ? 15 : 0); CHECK(game_valid(&g));
        // Picking it up keeps the tool in hand.
        dig_state d = {0};
        CHECK(steps_to_break(&d, &g, &lamp, 3) > 0);
        CHECK_INT(g.lamps, 1); CHECK(g.held == HELD_TOOL); CHECK(game_valid(&g));
    }

    // With more in stock the lamp stays in hand, and so it does if the last one can't be placed.
    game_state g; game_new(&g); g.lamps = 2;
    CHECK(place_lamp(&g, &floor)); CHECK_INT(g.lamps, 1); CHECK(g.held == HELD_LAMP);
    CHECK(!place_lamp(&g, &floor)); CHECK_INT(g.lamps, 1); CHECK(g.held == HELD_LAMP);
}

static void test_switch_while_digging(void) {
    game_state g; game_new(&g); game_select(&g, HELD_TOOL);
    world_set_block(62, 60, 10, SOFT); voxel_hit h = hit_at(62, 60, 10, 0, 1, 0); dig_state d = {0};
    for (int i = 0; i < 5; ++i) dig_step(&d, &g, &h, true, 0.1f);
    CHECK_NEAR(d.progress, 0.5f, 1e-4);
    game_select(&g, HELD_LAMP); CHECK(dig_step(&d, &g, &h, true, 0.1f) == DIG_NONE); CHECK_NEAR(d.progress, 0, 1e-6);
    game_select(&g, HELD_TOOL);
    for (int i = 0; i < 8; ++i) CHECK(dig_step(&d, &g, &h, true, 0.1f) == DIG_PROGRESS);
    CHECK(world_get_block(62, 60, 10) == SOFT);
}

// Whatever order the rules are applied in, the state stays one that can be saved.
static void test_play_stays_valid(void) {
    const voxel_hit floor = hit_at(64, 29, 10, 0, 1, 0), lamp = hit_at(64, 30, 10, 0, 1, 0);
    world_set_block(64, 30, 10, AIR);
    game_state g; game_new(&g);
    menu_state m = {0};
    uint32_t random = 1;
    int losses = 0, lifelines = 0, lanterns = 0, emptied = 0, out_of_fuel = 0;
    for (int i = 0; i < 20000; ++i) {
        random = random * 1664525u + 1013904223u;
        int n = random >> 20;
        switch ((random >> 16) % 14) {
        case 0: game_toggle_held(&g); break;
        case 1: game_select(&g, n % 2 ? HELD_LAMP : HELD_TOOL); break;
        case 2: if (place_lamp(&g, &floor)) emptied += !g.lamps; break;
        case 3: { dig_state d = {0}; steps_to_break(&d, &g, &lamp, 3); break; }
        case 4: if (g.carried < game_capacity(&g)) g.carried += 1; break;
        case 5: econ_sell(&g); break;
        case 6: econ_buy_lamp(&g); break;
        case 7: if (n % 8 == 0) lanterns += econ_buy_lantern(&g); break;
        case 8: if (n % 8 == 0) { econ_buy_tool(&g); econ_buy_pack(&g); } break;
        case 9: if (n % 4 == 0) econ_buy_stake(&g); break;
        case 10: if (n % 8 == 0) menu_open(&m, MENU_MACHINE, &g); break;
        case 11: lifelines += game_lifeline(&g); break;
        case 12: case 13:
            for (int s = n % 400; s > 0 && !survival_lost(&g); --s) {
                bool lit = g.fuel > 0;
                survival_step(&g, n % 5 == 0, false, 0.1f);
                out_of_fuel += lit && g.fuel <= 0;
                CHECK(game_valid(&g));
            }
            if (survival_lost(&g)) { game_apply_loss(&g); ++losses; }
            break;
        }
        if (i % 2500 == 2499) g.credits += 1500; // a good vein
        if (!game_valid(&g)) { printf("invalid after step %d\n", i); CHECK(false); return; }
    }
    CHECK(losses > 0); CHECK(lifelines > 0); CHECK_INT(lanterns, 1); CHECK(emptied > 0); CHECK(out_of_fuel > 0);
}

static void test_debug_flag(void) {
    unsetenv("CAVEDIVE_DEBUG"); player_toggle_flying(); CHECK(!player.flying);
    setenv("CAVEDIVE_DEBUG", "0", 1); player_toggle_flying(); CHECK(!player.flying);
    setenv("CAVEDIVE_DEBUG", "1", 1); player_toggle_flying(); CHECK(player.flying);
    player_toggle_flying(); CHECK(!player.flying);
}

int main(void) {
    game_state g;
    world_fill(STONE); light_init(); game_new(&g); game_select(&g, HELD_TOOL);
    player_spawn((vec3s){ 400, 30, 400 });
    test_rock(&g);
    test_agate(&g);
    test_lamps(&g);
    test_refused_placements(&g);
    test_caches(&g);
    test_spawn_floor();
    test_loss();
    test_crosshair();
    test_object_in_hand();
    test_ladders();
    test_lamp_against_ladder();
    test_last_lamp();
    test_switch_while_digging();
    test_play_stays_valid();
    test_debug_flag();
    PROBE_END();
}
