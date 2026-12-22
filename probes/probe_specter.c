#include <string.h>
#include "probe.h"

#define DT (1.0f / 60.0f)

static void air_box(int x0, int y0, int z0, int x1, int y1, int z1) {
    for (int z = z0; z <= z1; ++z) for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) world_write_block(x, y, z, AIR);
}

// Solid rock and nothing else: no specters, caches or room.
static void rock(void) {
    world_fill(STONE);
    wrld.has_machine = false;
    caches.count = 0;
    game_new(&game);
    specters_clear();
}

// Call after carving: the light, and no floods of the world before.
static void ready(void) {
    light_init();
    light_rebuild_all();
    reach_fill((int[3]){ 0, 0, 0 });
}

// A tunnel 1 wide and 2 high along x from 100 to x1, at y 30, z 100.
static void tunnel(int x1) {
    rock();
    air_box(100, 30, 100, x1, 31, 100);
    ready();
}

static vec3s foot(int x, int y, int z) { return (vec3s){ (float)x, y - 0.45f, (float)z }; }
static vec3s feet(int x, int y, int z) { return (vec3s){ (float)x, y - 0.499f, (float)z }; }
static specter *spawn(int x, int y, int z, specter_mood mood) { return specter_add(foot(x, y, z), mood); }

static void put(int x, int y, int z, block_type b) {
    world_set_block(x, y, z, b);
    light_block_changed(x, y, z);
}

static float flat(vec3s a, vec3s b) { return glms_vec3_distance(a, b); }

static int step(vec3s player_feet, float noise, float dt) {
    game.game_time += dt;
    specter_frame f = { .dt = dt, .feet = player_feet, .noise = noise };
    return specters_update(&f);
}

// Steps for this long; the hits in it.
static int run(vec3s player_feet, float noise, float seconds) {
    int hits = 0;
    for (int i = 0; i < (int)lroundf(seconds / DT); ++i) hits += step(player_feet, noise, DT);
    return hits;
}

static bool overlaps_rock(const specter *s) {
    vec3s p = s->position;
    for (int x = block_coord(p.x - 0.299f); x <= block_coord(p.x + 0.299f); ++x)
        for (int y = block_coord(p.y + 0.001f); y <= block_coord(p.y + 1.899f); ++y)
            for (int z = block_coord(p.z - 0.299f); z <= block_coord(p.z + 0.299f); ++z)
                if (world_blocks_player(x, y, z)) return true;
    return false;
}

static size_t living(void) {
    size_t n = 0;
    for (size_t i = 0; i < specters.count; ++i) n += specters.items[i].mood != SPECTER_DYING;
    return n;
}

static float to_room(vec3s p) {
    vec3s q = p;
    for (int i = 0; i < 3; ++i) q.raw[i] = fminf(fmaxf(p.raw[i], wrld.room_min[i] - 0.5f), wrld.room_max[i] + 0.5f);
    return flat(p, q);
}

static void test_placing(void) {
    world_generate(WORLD_SEED);
    caches.count = 0;
    light_init();
    light_rebuild_all();
    game_new(&game);
    const vec3s spawn_at = world_spawn_point();
    specters_reset(7, spawn_at);
    CHECK_INT(specters.count, SPECTERS_WILD);
    static vec3s first[SPECTERS_WILD];
    for (size_t i = 0; i < specters.count && i < SPECTERS_WILD; ++i) {
        const specter *s = &specters.items[i];
        int x = block_coord(s->position.x), y = block_coord(s->position.y + 0.45f), z = block_coord(s->position.z);
        CHECK(reach_has(x, y, z));
        CHECK(!territory_claimed(x, y, z));
        CHECK(to_room(s->position) >= 24);
        CHECK(flat(s->position, spawn_at) >= 24);
        CHECK(s->wild && s->mood == SPECTER_CALM);
        for (size_t j = 0; j < i; ++j) CHECK(s->seed != specters.items[j].seed);
        first[i] = s->position;
    }
    specters_reset(7, spawn_at);
    CHECK_INT(specters.count, SPECTERS_WILD);
    for (size_t i = 0; i < specters.count && i < SPECTERS_WILD; ++i) CHECK_NEAR(flat(specters.items[i].position, first[i]), 0, 0);
    specters_clear();
    run(spawn_at, 0, 2);
    CHECK_INT(specters.count, 0);
}

static void test_hearing(void) {
    const struct { int at; float noise; specter_mood mood; } cases[] = {
        { 9, 10, SPECTER_HUNTING }, { 11, 10, SPECTER_CALM }, { 17, 18, SPECTER_HUNTING }, { 19, 18, SPECTER_CALM } };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        tunnel(130);
        spawn(100 + cases[i].at, 30, 100, SPECTER_CALM);
        step(feet(100, 30, 100), cases[i].noise, DT);
        CHECK_INT(specters.items[0].mood, cases[i].mood);
    }
    // Through rock, with no way round: a third of the noise in a straight line.
    for (int gap = 3; gap <= 4; ++gap) {
        rock();
        air_box(100, 30, 100, 110, 31, 100);
        air_box(100, 30, 100 + gap, 110, 31, 100 + gap);
        ready();
        spawn(105, 30, 100 + gap, SPECTER_CALM);
        step(feet(105, 30, 100), 10, DT);
        CHECK_INT(specters.items[0].mood, gap == 3 ? SPECTER_HUNTING : SPECTER_CALM);
    }
    // Crouched, 3 blocks off with rock between, so that its drift never brings it within 1.
    rock();
    air_box(100, 30, 100, 110, 31, 100);
    air_box(100, 30, 103, 110, 31, 103);
    ready();
    spawn(105, 30, 103, SPECTER_CALM);
    for (int i = 0; i < 3600; ++i) {
        step(feet(105, 30, 100), 0, DT);
        CHECK_INT(specters.items[0].mood, SPECTER_CALM);
        CHECK(!overlaps_rock(&specters.items[0]));
    }
    tunnel(130);
    specter *s = spawn(105, 30, 100, SPECTER_CALM);
    s->position.x = 104.9f;
    step(feet(104, 30, 100), 0, DT);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
}

static void test_silence(void) {
    tunnel(130);
    spawn(114, 30, 100, SPECTER_CALM);
    step(feet(100, 30, 100), 18, DT);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
    // The player moves off without a sound (into the rock below, behind it): it goes to where it heard them, and faces
    // that way.
    run(feet(125, 20, 100), 0, 1);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
    CHECK_NEAR(fabsf(specters.items[0].yaw), 180, 0.1);
    run(feet(100, 20, 100), 0, 1.9f);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
    run(feet(100, 20, 100), 0, 0.2f);
    CHECK_INT(specters.items[0].mood, SPECTER_SEARCHING);
    CHECK_NEAR(specters.items[0].position.x, 100, 0.01); // 14 blocks at 4.9 a second
    run(feet(100, 20, 100), 0, 7.6f); // there for 2.9 + 0.2 - 14 / 4.9 = 0.24 s already
    CHECK_INT(specters.items[0].mood, SPECTER_SEARCHING);
    run(feet(100, 20, 100), 0, 0.4f);
    CHECK_INT(specters.items[0].mood, SPECTER_CALM);
    CHECK(specters.items[0].anger > 0.3f);
    run(feet(100, 20, 100), 0, 0.5f);
    CHECK_NEAR(specters.items[0].anger, 0, 0);
}

static void test_bends(void) {
    rock();
    air_box(100, 30, 100, 106, 31, 100);
    air_box(106, 30, 100, 106, 31, 106);
    air_box(106, 30, 106, 110, 31, 106);
    ready();
    spawn(110, 30, 106, SPECTER_CALM);
    int hits = 0;
    for (int i = 0; i < 300 && !hits; ++i) {
        hits += step(feet(100, 30, 100), i ? 0 : 18, DT);
        CHECK(!overlaps_rock(&specters.items[0]));
    }
    CHECK_INT(hits, 1);
    // A wide way: corners are cut, and still nothing is entered.
    rock();
    air_box(100, 30, 100, 110, 33, 106);
    air_box(104, 30, 102, 106, 33, 104);
    for (int z = 102; z <= 104; ++z) for (int y = 30; y <= 33; ++y) for (int x = 104; x <= 106; ++x) world_write_block(x, y, z, STONE);
    ready();
    spawn(110, 32, 106, SPECTER_CALM);
    hits = 0;
    for (int i = 0; i < 400 && !hits; ++i) {
        hits += step(feet(100, 30, 100), 18, DT);
        CHECK(!overlaps_rock(&specters.items[0]));
    }
    CHECK_INT(hits, 1);
}

// No way through to the noise: it stops at the nearest point it can reach, and takes a new way as soon as there is one.
static void test_no_way(void) {
    rock();
    air_box(100, 30, 100, 110, 31, 100);
    air_box(100, 30, 103, 105, 31, 103);
    ready();
    spawn(106, 30, 100, SPECTER_CALM); // within 10 / 3 of the player
    for (int i = 0; i < 120; ++i) step(feet(105, 30, 103), 10, DT);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
    CHECK_NEAR(specters.items[0].position.x, 105, 0.01);
    CHECK_NEAR(specters.items[0].position.z, 100, 0.01);
    for (int z = 101; z <= 102; ++z) { put(105, 30, z, AIR); put(105, 31, z, AIR); }
    run(feet(105, 30, 103), 10, 1);
    CHECK_NEAR(specters.items[0].position.z, 103, 0.01);
}

static void test_hits(void) {
    tunnel(130);
    spawn(101, 30, 100, SPECTER_CALM);
    game.dark = 1;
    float at[2] = { 0 };
    int hits = 0;
    for (int i = 1; i <= 130 && hits < 2; ++i)
        if (step(feet(100, 30, 100), 10, DT)) {
            survival_hit(&game);
            at[hits++] = i * DT;
            CHECK_NEAR(game.dark, 1 - 0.25f * hits, 1e-6);
        }
    CHECK_INT(hits, 2);
    CHECK_NEAR(at[0], 0.4f, 2.5f * DT);
    CHECK_NEAR(at[1] - at[0], 1.5f, 1.5f * DT);

    tunnel(130);
    spawn(101, 30, 100, SPECTER_CALM);
    CHECK_INT(run(feet(100, 30, 100), 10, 0.2f), 0);
    CHECK(specters.items[0].lunge > 0.3f);
    CHECK_INT(run(feet(103, 30, 100), 0, 0.3f), 0);

    tunnel(130); // killed in mid-lunge: it dies in that pose, and never hits
    spawn(101, 30, 100, SPECTER_CALM);
    run(feet(100, 30, 100), 10, 0.2f);
    float lunge = specters.items[0].lunge;
    specter_kill(0, BY_DRILL);
    CHECK_INT(run(feet(100, 30, 100), 10, 0.5f), 0);
    CHECK_NEAR(specters.items[0].lunge, lunge, 0);

    rock(); // rock between: two cells that meet at an edge only, so the centres are 1.42 apart
    air_box(100, 30, 100, 100, 31, 100);
    air_box(101, 30, 101, 101, 31, 101);
    ready();
    spawn(101, 30, 101, SPECTER_CALM);
    CHECK_INT(run(feet(100, 30, 100), 10, 3), 0);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
    CHECK_NEAR(flat(specters.items[0].position, foot(101, 30, 101)), 0, 0.01);
}

static void test_hurt(void) {
    game_state g;
    game_new(&g);
    g.dark = 0.5f;
    for (int i = 0; i < 10; ++i) survival_step(&g, true, true, 0.1f);
    CHECK_NEAR(g.dark, 0.5f, 0);
    for (int i = 0; i < 10; ++i) survival_step(&g, true, false, 0.1f);
    CHECK_NEAR(g.dark, 0.75f, 1e-5);
    game_select(&g, HELD_TOOL);
    game_state other = g;
    survival_step(&g, false, true, 0.1f);
    survival_step(&other, false, false, 0.1f);
    CHECK_NEAR(g.dark, other.dark, 0);
    g.dark = 0.1f;
    survival_hit(&g);
    CHECK_NEAR(g.dark, 0, 0);
    CHECK(game_valid(&g));
}

// Review focus 4.
static void test_long_frames_and_pauses(void) {
    tunnel(130);
    spawn(101, 30, 100, SPECTER_CALM);
    run(feet(100, 30, 100), 10, 0.3f);
    specter before = specters.items[0];
    for (int i = 0; i < 100; ++i) CHECK_INT(step(feet(100, 30, 100), 18, 0), 0);
    CHECK(!memcmp(&before, &specters.items[0], sizeof before));
    int first = step(feet(100, 30, 100), 10, 0.1f);
    CHECK(first + step(feet(100, 30, 100), 10, 10.0f) == 1); // one hit: a frame is 0.1 s at most, so the next is still far
    // Two at once land one hit between them.
    tunnel(130);
    spawn(101, 30, 100, SPECTER_CALM);
    air_box(99, 30, 100, 99, 31, 100);
    spawn(99, 30, 100, SPECTER_CALM);
    int most = 0;
    for (int i = 0; i < 40; ++i) {
        int n = step(feet(100, 30, 100), 10, DT);
        most = n > most ? n : most;
    }
    CHECK_INT(most, 1);
}

static void test_light(void) {
    rock();
    air_box(100, 30, 100, 140, 31, 100);
    for (int x = 104; x <= 140; x += 8) world_write_block(x, 30, 100, LAMP);
    ready();
    const vec3s ear = feet(100, 30, 100);
    spawn(116, 30, 100, SPECTER_CALM);
    step(ear, 18, DT);
    CHECK_INT(specters.items[0].mood, SPECTER_HUNTING);
    float x0 = specters.items[0].position.x;
    run(ear, 0, 1);
    CHECK_NEAR(x0 - specters.items[0].position.x, 2.94f, 0.1f);
    run(ear, 0, 2.8f);
    CHECK_INT(living(), 1);
    run(ear, 0, 0.3f);
    CHECK_INT(living(), 0);
    CHECK_INT(specters.items[0].mood, SPECTER_DYING);
    CHECK_INT(game.carried, 0);
    CHECK_INT(game.specters_left, SPECTERS_WILD);
    run(ear, 0, 2);
    CHECK_INT(specters.count, 0);
}

// It comes back after 300 s, far enough off; and a drill kill calls those within 24 steps.
static void test_return_and_call(void) {
    rock();
    air_box(250, 45, 256, 310, 46, 256); // joined to the spawn point
    ready();
    game.specters_left = 1;
    specters_reset(3, feet(252, 45, 256));
    CHECK_INT(specters.count, 1);
    specter_kill(0, BY_LIGHT);
    CHECK_INT(living(), 0);
    game.game_time = 298;
    run(feet(252, 45, 256), 0, 1);
    CHECK_INT(specters.count, 0);
    game.game_time = 300;
    run(feet(252, 45, 256), 0, 0.5f);
    CHECK_INT(specters.count, 1);
    CHECK(specters.items[0].wild && specters.items[0].position.x >= 252 + 32);
    // No cell is free while the player is in the middle: it tries again.
    specter_kill(0, BY_DRILL);
    game.game_time += 400;
    run(feet(280, 45, 256), 0, 3);
    CHECK_INT(living(), 0);
    run(feet(252, 45, 256), 0, 1.5f);
    CHECK_INT(living(), 1);

    tunnel(160);
    spawn(100, 30, 100, SPECTER_CALM);
    spawn(124, 30, 100, SPECTER_CALM);
    spawn(126, 30, 100, SPECTER_CALM);
    specter_kill(0, BY_DRILL);
    CHECK_INT(specters.items[1].mood, SPECTER_CALLED);
    CHECK_INT(specters.items[2].mood, SPECTER_CALM);
    run(feet(100, 20, 100), 0, 5.5f);
    CHECK_INT(specters.items[1].mood, SPECTER_SEARCHING); // the dead one is gone, and the last took its place
    CHECK_NEAR(specters.items[1].position.x, 100, 0.01);
}

// The call of a drill kill is one of the frame's 4 floods, though it comes before the update.
static void test_call_counts(void) {
    tunnel(200);
    spawn(100, 30, 100, SPECTER_CALM);
    for (int i = 0; i < 4; ++i) {
        specter *s = spawn(132 + 8 * i, 30, 100, SPECTER_CALM); // awake, and too far to be called
        s->mood = SPECTER_SEARCHING;
        s->goal[0] -= 5; // a goal of its own, so each needs a flood
    }
    specter_kill(0, BY_DRILL);
    step(feet(100, 20, 100), 0, DT);
    int filled = flood_ready((int[3]){ 100, 30, 100 });
    for (int i = 0; i < 4; ++i) filled += flood_ready((int[3]){ 127 + 8 * i, 30, 100 });
    CHECK_INT(filled, 4);
    // The next frame has 4 again.
    step(feet(100, 20, 100), 0, DT);
    CHECK(flood_ready((int[3]){ 151, 30, 100 }));
}

static void test_room(void) {
    rock();
    air_box(100, 30, 100, 130, 31, 100);
    wrld.has_machine = true;
    for (int i = 0; i < 3; ++i) {
        wrld.room_min[i] = (int[3]){ 96, 30, 98 }[i];
        wrld.room_max[i] = (int[3]){ 99, 31, 102 }[i];
    }
    ready();
    spawn(112, 30, 100, SPECTER_CALM);
    int steps = 0;
    for (; steps < 600 && living(); ++steps) step(feet(98, 30, 100), 18, DT);
    CHECK(steps < 600);
    CHECK_INT(specters.items[0].mood, SPECTER_DYING);
    CHECK(specters.items[0].burn < 1);
    CHECK(specters.items[0].position.x - 0.3f > 99.5f); // never touched it
    CHECK(specters.items[0].position.x - 0.3f <= 100.5f);
    wrld.has_machine = false;
}

static void test_guard(void) {
    tunnel(130);
    spawn(110, 30, 100, SPECTER_CALM);
    // Its body's centre is at y 30.5.
    specters.items[0].position.y = 30.0f - 0.95f; // centre at y 30
    CHECK(specters_guard(114, 30, 100));
    CHECK(!specters_guard(115, 30, 100));
    game_select(&game, HELD_TOOL);
    voxel_hit near = { .hit = true, .block = { 113, 29, 100 }, .normal = { 0, 1, 0 } };
    voxel_hit far = { .hit = true, .block = { 115, 29, 100 }, .normal = { 0, 1, 0 } };
    game.tool_tier = 2;
    dig_state d = { 0 };
    CHECK_INT(dig_step(&d, &game, &near, true, 0.1f), DIG_NONE);
    CHECK_INT(dig_crosshair(&game, &near, true), CROSSHAIR_BLOCKED);
    CHECK_INT(dig_crosshair(&game, &near, false), CROSSHAIR_IDLE);
    CHECK_INT(dig_step(&d, &game, &far, true, 0.1f), DIG_PROGRESS);
    game_select(&game, HELD_LAMP);
    CHECK_INT(dig_crosshair(&game, &near, true), CROSSHAIR_BLOCKED);
    specter_kill(0, BY_DRILL);
    CHECK(!specters_guard(113, 29, 100));
    game_select(&game, HELD_TOOL);
    CHECK_INT(dig_step(&d, &game, &near, true, 0.1f), DIG_PROGRESS);
}

// Review focus 2. With the values as they are, one 2 blocks from the lamp has 4.5 blocks to go at 1 a second and burns first,
// so the open tunnel's lamp is 3 away.
static void test_lamp_beside(void) {
    for (int open = 0; open < 2; ++open) {
        if (open) tunnel(140);
        else tunnel(105); // a dead end shorter than the light
        const int x = open ? 120 : 100, lamp = x + (open ? 3 : 2);
        spawn(x, 30, 100, SPECTER_CALM);
        put(lamp, 30, 100, LAMP);
        int was = x, before = 0, flips = 0;
        for (int i = 0; i < 600; ++i) {
            step(feet(110, 20, 100), 0, DT);
            if (!specters.count) break;
            int now = block_coord(specters.items[0].position.x);
            if (now != was) {
                flips += now == before;
                before = was;
                was = now;
            }
        }
        if (!open) {
            CHECK_INT(living(), 0);
        } else {
            CHECK_INT(living(), 1);
            CHECK(!territory_claimed(was, 30, 100));
            CHECK(flips <= 2);
        }
    }
}

// Review focus 3.
static void test_loss(void) {
    tunnel(160);
    game.stake = 30;
    game.carried = 5;
    const vec3s fell = feet(130, 30, 100);
    spawn(131, 30, 100, SPECTER_CALM);
    spawn(133, 30, 100, SPECTER_CALM);
    spawn(128, 30, 100, SPECTER_CALM);
    run(fell, 10, 0.5f);
    for (size_t i = 0; i < 3; ++i) CHECK_INT(specters.items[i].mood, SPECTER_HUNTING);
    specters.count = 3;
    int units = game_apply_loss(&game), at[3];
    CHECK(cache_drop(130, 30, 100, units, at));
    specters_calm();
    for (size_t i = 0; i < 3; ++i) CHECK_INT(specters.items[i].mood, SPECTER_CALM);
    CHECK_INT(specters.count, 3);
    specters.count = 0;
    specters_reset(5, feet(100, 30, 100)); // gathering is on; its wild ones are not for this test
    specters.count = 0;
    run(feet(at[0] - 23, 30, 100), 0, 2);
    CHECK_INT(specters.count, 0);
    for (int i = 0; i < 90 && !specters.count; ++i) step(feet(at[0] - 24, 30, 100), 0, DT);
    CHECK_INT(specters.count, stake_bonus(30));
    for (size_t i = 0; i < specters.count; ++i) {
        const specter *s = &specters.items[i];
        CHECK(!s->wild && s->mood == SPECTER_CALM);
        CHECK(!memcmp(s->home, at, sizeof at));
        CHECK(flat(s->position, feet(at[0] - 24, 30, 100)) >= 24);
        CHECK(flat(s->position, foot(at[0], at[1], at[2])) <= 12.5f);
    }
    // They stay near where they gathered.
    vec3s posts[5];
    for (size_t i = 0; i < specters.count; ++i) posts[i] = specters.items[i].position;
    run(feet(at[0] - 30, 30, 100), 0, 60);
    CHECK_INT(specters.count, stake_bonus(30));
    for (size_t i = 0; i < specters.count; ++i) CHECK(flat(specters.items[i].position, posts[i]) <= 5.01f);
    // A killed one lowers the cache's number and doesn't come back.
    specter_kill(0, BY_LIGHT);
    CHECK_INT(caches.items[0].specters, 1);
    run(feet(at[0] - 30, 30, 100), 0, 3);
    CHECK_INT(specters.count, 1);
    // With the cache gone, the rest leave once the player is 48 away.
    CHECK_INT(cache_take(at[0], at[1], at[2], 10), 5);
    run(feet(at[0] - 30, 30, 100), 0, 0.5f);
    CHECK_INT(specters.count, 1);
    run(feet(at[0] - 60, 30, 100), 0, 0.5f);
    CHECK_INT(specters.count, 0);
    // None gather in a clear cave, whatever a cache says.
    CHECK(cache_drop(130, 30, 100, 3, at));
    caches.items[0].specters = 3;
    game.specters_left = 0;
    run(feet(100, 30, 100), 0, 3);
    CHECK_INT(specters.count, 0);
}

static void test_blade(void) {
    tunnel(160);
    game.specters_left = 1;
    int at[3];
    CHECK(cache_drop(130, 30, 100, 3, at));
    caches.items[0].specters = 2;
    spawn(105, 30, 100, SPECTER_CALM);
    spawn(120, 30, 100, SPECTER_HUNTING)->wild = false;
    specter_kill(0, BY_BLADE);
    CHECK_INT(game.specters_left, 0);
    CHECK_INT(living(), 0);
    CHECK_INT(caches.items[0].specters, 0);
}

// The debug aid's K: 12 steps along the tunnel, outside the count, also when none are left.
static void test_debug_place(void) {
    tunnel(160);
    game.specters_left = 0;
    CHECK(specter_debug_place(feet(100, 30, 100), (vec3s){ 1, 0, 0 }));
    CHECK_INT((int)specters.count, 1);
    CHECK(!specters.items[0].wild && specters.items[0].mood == SPECTER_CALM);
    CHECK_NEAR(specters.items[0].position.x, 112, 1e-5);
    CHECK(!specter_debug_place(feet(100, 30, 100), (vec3s){ 1, 0, 0 })); // the only such cell is taken
    specter_kill(0, BY_BLADE);
    CHECK_INT(game.specters_left, 0);
    CHECK(specter_debug_place(feet(100, 30, 100), (vec3s){ 1, 0, 0 })); // and free again once that one is dead
    rock(); // a way both ways: a second press gives the other
    air_box(80, 30, 100, 120, 31, 100);
    ready();
    for (int i = 0; i < 2; ++i) CHECK(specter_debug_place(feet(100, 30, 100), (vec3s){ 1, 0, 0 }));
    CHECK_NEAR(specters.items[0].position.x, 112, 1e-5);
    CHECK_NEAR(specters.items[1].position.x, 88, 1e-5);
    tunnel(105); // too short
    CHECK(!specter_debug_place(feet(100, 30, 100), (vec3s){ 1, 0, 0 }));
    CHECK_INT((int)specters.count, 0);
}

int main(void) {
    test_debug_place();
    test_placing();
    test_hearing();
    test_silence();
    test_bends();
    test_no_way();
    test_hits();
    test_hurt();
    test_long_frames_and_pauses();
    test_light();
    test_return_and_call();
    test_call_counts();
    test_room();
    test_guard();
    test_lamp_beside();
    test_loss();
    test_blade();
    PROBE_END();
}
