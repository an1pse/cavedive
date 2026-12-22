// Saving and loading. `probe_save full` also loads every damaged file that passes validation, which takes minutes.
// `probe_save make-version3 <path>` wrote probes/fixtures/version3.bin, once. `make-version4 <path>` wrote version4.bin, once, and
// `make-version5 <path>` version5.bin.
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include "probe.h"

static char dir[512], path[600], tmp_path[600];

// Where the fields sit in a file. This is the format players have on disk, so it's spelled out here.
enum {
    AT_MAGIC = 0, AT_VERSION = 4, AT_SEED = 8, AT_CREDITS = 12, AT_STAKE = 16, AT_TOOL = 20, AT_LANTERN = 24,
    AT_PACK = 25, AT_LAMPS = 29, AT_HELD = 33, AT_CARRIED = 37, AT_FUEL = 41, AT_DARK = 45, AT_OWNED = 49, AT_TIME = 50,
    AT_LADDERS = 54, AT_BEACONS = 58, AT_BLADE = 62, AT_SPECTERS = 63, AT_FEET = 67, AT_YAW = 79, AT_PITCH = 83,
    AT_N_EDITS = 87, AT_EDITS = 91,
    V2_AT_EDITS = 78, // version 2 has no AT_LADDERS, version 3 no AT_BEACONS, and version 4 no AT_BLADE or AT_SPECTERS
    V3_AT_EDITS = 82, V4_AT_EDITS = 86,
    V3_AT_HELD = AT_HELD,
    RECORD_BYTES = 14, // a ladder
    BEACON_BYTES = 13, // x, y, z, colour
    CACHE_BYTES = 17 // x, y, z, units, specters; 16 before version 5, without the last
};

typedef struct { uint8_t bytes[4096]; size_t size; } file_image;

static file_image read_image(const char *p) {
    file_image f = {0};
    FILE *in = fopen(p, "rb");
    CHECK(in != NULL);
    if (!in) return f;
    f.size = fread(f.bytes, 1, sizeof f.bytes, in);
    CHECK(f.size < sizeof f.bytes);
    fclose(in);
    return f;
}

static void write_image(const char *p, const void *bytes, size_t size) {
    FILE *out = fopen(p, "wb");
    CHECK(out != NULL);
    if (!out) return;
    CHECK(fwrite(bytes, 1, size, out) == size);
    CHECK(fclose(out) == 0);
}

static bool exists(const char *p) { struct stat s; return stat(p, &s) == 0; }

static void put32(uint8_t *at, uint32_t v) { for (int i = 0; i < 4; ++i) at[i] = (uint8_t)(v >> 8 * i); }
static uint32_t get32(const uint8_t *at) { return at[0] | at[1] << 8 | at[2] << 16 | (uint32_t)at[3] << 24; }
static uint32_t float_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

static void fresh_game(void) {
    world_generate(WORLD_SEED);
    caches.count = 0;
    placed_ladders.count = 0;
    placed_beacons.count = 0;
    game_new(&game);
    light_rebuild_all();
}

static void change(int x, int y, int z, block_type b) {
    world_set_block(x, y, z, b);
    light_block_changed(x, y, z);
}

// A game in progress whose save is small: five edited cells, two of them caches.
static void small_game(void) {
    fresh_game();
    int at[3];
    change(256, 46, 256, LAMP);
    change(100, 30, 100, AIR); change(100, 30, 100, STONE);
    change(258, 45, 256, AIR); CHECK(cache_drop(258, 45, 256, 4, at));
    change(90, 20, 300, AIR); CHECK(cache_drop(90, 20, 300, 9, at));
    change(64, 10, 63, AIR);
    game = (game_state){ .credits = 321, .stake = 7, .tool_tier = 1, .has_lantern = true, .pack_tier = 1, .lamps = 2,
        .held = HELD_LAMP, .carried = 13, .fuel = 33.5f, .dark = 0.75f, .game_time = 12.25f, .ladders = 2 };
}

static ladder_plan plan(block_type type, int x, int y, int z, int length) {
    return (ladder_plan){ block_is_bridge(type) ? LADDER_ACROSS : LADDER_UP, type, { x, y, z }, length };
}

// The small game with two ladders placed and two in stock, one of them in hand. That adds five edited cells.
static void ladder_game(void) {
    small_game();
    game.ladders = 4;
    game.held = HELD_LADDER;
    // The later one in the file is placed first. Neither depends on what generation put there.
    const ladder_plan bridge = plan(BRIDGE_Z, 200, 40, 310, 2), wall = plan(LADDER_PX, 120, 30, 110, 3);
    CHECK(ladder_place(&game, &bridge)); CHECK(ladder_place(&game, &wall));
}

// Places a beacon at an empty cell, as a player would on the floor under it. The cell is cleared first.
static void put_beacon(int x, int y, int z) {
    change(x, y, z, AIR);
    voxel_hit hit = { .hit = true, .block = { x, y - 1, z }, .normal = { 0, 1, 0 } };
    CHECK(beacon_place(&game, &hit));
}

// The ladder game with a beacon in hand and two placed, in colours 0 and 3, at (300,41,300) and (306,41,300).
// Four are placed and the ones in colours 1 and 2 dug up, so that the list is in an order of its own, [0, 3].
static void beacon_game(void) {
    ladder_game();
    game.beacons = 5;
    for (int i = 0; i < 4; ++i) put_beacon(300 + 2 * i, 41, 300);
    CHECK(beacon_take(&game, 302, 41, 300)); CHECK(beacon_take(&game, 304, 41, 300));
    CHECK_INT(game.beacons, 3); CHECK_INT((int)placed_beacons.count, 2);
    game.held = HELD_BEACON;
}

// --- Everything save_read may change, to tell whether it did.

typedef struct {
    uint64_t blocks, light, edits, caches, ladders, beacons;
    size_t n_edits, n_caches, n_ladders, n_beacons;
    uint32_t seed;
    game_state game;
} snapshot;

static uint64_t hash(uint64_t h, const void *data, size_t n) {
    const uint8_t *p = data;
    uint64_t word;
    for (; n >= 8; n -= 8, p += 8) { memcpy(&word, p, 8); h = (h ^ word) * 0x100000001B3u; h ^= h >> 29; }
    for (; n; --n, ++p) h = (h ^ *p) * 0x100000001B3u;
    return h;
}

static snapshot quick_snapshot(void) {
    snapshot s = { .n_edits = world_edits.count, .n_caches = caches.count, .n_ladders = placed_ladders.count,
        .n_beacons = placed_beacons.count,        .seed = wrld.seed, .game = game };
    for (size_t i = 0; i < world_edits.count; ++i) {
        s.edits = hash(s.edits, &world_edits.items[i].index, sizeof(int32_t));
        s.edits = hash(s.edits, &world_edits.items[i].type, 1);
    }
    for (size_t i = 0; i < caches.count; ++i) s.caches = hash(s.caches, &caches.items[i], sizeof caches.items[i]);
    // Added up, so that the order doesn't count: saving sorts the records.
    for (size_t i = 0; i < placed_ladders.count; ++i) s.ladders += hash(1, &placed_ladders.items[i], sizeof(ladder_record));
    for (size_t i = 0; i < placed_beacons.count; ++i) s.beacons += hash(1, &placed_beacons.items[i], sizeof(placed_beacon));
    return s;
}

static snapshot full_snapshot(void) {
    snapshot s = quick_snapshot();
    for (int i = 0; i < GRID_AREA; ++i) s.blocks = hash(s.blocks, wrld.chunks[i].blocks, CHUNK_VOLUME);
    for (int z = 0; z < WORLD_BLOCKS; ++z)
        for (int y = 0; y < CHUNK_SIZE; ++y)
            for (int x = 0; x < WORLD_BLOCKS; ++x) {
                uint8_t l[2] = { light_get(LIGHT_FIXED, x, y, z), light_get(LIGHT_GREEN, x, y, z) };
                s.light = hash(s.light, l, 2);
            }
    return s;
}

static bool same_game(const game_state *a, const game_state *b) {
    return a->credits == b->credits && a->stake == b->stake && a->tool_tier == b->tool_tier
        && a->has_lantern == b->has_lantern && a->pack_tier == b->pack_tier && a->lamps == b->lamps && a->held == b->held
        && a->ladders == b->ladders && a->beacons == b->beacons && a->has_blade == b->has_blade
        && a->specters_left == b->specters_left && a->carried == b->carried && a->machine_owned == b->machine_owned
        && float_bits(a->fuel) == float_bits(b->fuel) && float_bits(a->dark) == float_bits(b->dark)
        && float_bits(a->game_time) == float_bits(b->game_time);
}

static bool same(const snapshot *a, const snapshot *b) {
    return a->blocks == b->blocks && a->light == b->light && a->edits == b->edits && a->caches == b->caches
        && a->n_edits == b->n_edits && a->n_caches == b->n_caches
        && a->ladders == b->ladders && a->n_ladders == b->n_ladders && a->beacons == b->beacons
        && a->n_beacons == b->n_beacons && a->seed == b->seed && same_game(&a->game, &b->game);
}

// save_read must refuse the file at `path` and touch neither its outputs nor, as far as is quick to see, the game.
static bool refused(void) {
    snapshot before = quick_snapshot();
    vec3s feet = { 1, 2, 3 };
    float yaw = 4, pitch = 5;
    if (save_read(path, &feet, &yaw, &pitch)) return false;
    snapshot after = quick_snapshot();
    return same(&before, &after) && feet.x == 1 && feet.y == 2 && feet.z == 3 && yaw == 4 && pitch == 5;
}

// What any loaded game must satisfy, judged from the live state rather than the file.
static bool state_is_valid(vec3s feet, float yaw, float pitch) {
    const game_state *g = &game;
    bool ok = g->credits >= 0 && g->stake >= 0 && g->stake <= 100 && g->lamps >= 0 && g->ladders >= 0 && g->beacons >= 0
        && g->tool_tier >= 0 && g->tool_tier < 3
        && (g->held == HELD_TOOL || (g->held == HELD_LAMP && g->lamps > 0) || (g->held == HELD_LADDER && g->ladders > 0)
            || (g->held == HELD_BEACON && g->beacons > 0))
        && g->pack_tier >= 0 && g->pack_tier < 4 && g->specters_left >= 0 && g->specters_left <= SPECTERS_WILD;
    if (!ok) return false; // the tiers index tables below
    ok = g->carried >= 0 && g->carried <= game_capacity(g) && g->fuel >= 0 && g->fuel <= game_fuel_max(g)
        && g->dark >= 0 && g->dark <= 1 && g->machine_owned == (g->stake == 100)
        && isfinite(g->game_time) && g->game_time >= 0 && isfinite(yaw) && isfinite(pitch)
        && feet.x >= -0.5f && feet.x < WORLD_BLOCKS - 0.5f && feet.y >= -0.5f && feet.y < CHUNK_SIZE - 0.5f
        && feet.z >= -0.5f && feet.z < WORLD_BLOCKS - 0.5f;

    size_t cache_blocks = 0;
    for (int i = 0; i < GRID_AREA; ++i)
        for (int b = 0; b < CHUNK_VOLUME; ++b) {
            ok &= wrld.chunks[i].blocks[b] < BLOCK_COUNT;
            cache_blocks += wrld.chunks[i].blocks[b] == CACHE;
        }
    ok &= cache_blocks == caches.count && ladders_consistent() && beacons_consistent();
    for (size_t i = 0; i < caches.count; ++i) {
        const mineral_cache *c = &caches.items[i];
        ok &= c->units > 0 && c->specters >= 0 && c->specters <= SPECTERS_PER_CACHE_MAX && world_get_block(c->pos[0], c->pos[1], c->pos[2]) == CACHE;
        for (size_t j = 0; j < i; ++j) ok &= memcmp(c->pos, caches.items[j].pos, sizeof c->pos) != 0;
    }
    for (int a = 0; a < WORLD_BLOCKS; ++a)
        ok &= world_get_block(a, 0, a) == BOUNDARY && world_get_block(a, CHUNK_SIZE - 1, a) == BOUNDARY;
    const int *m = wrld.machine_origin;
    for (int i = 0; i < 27; ++i) ok &= block_is_machine(world_get_block(m[0] + i % 3, m[1] + i / 3 % 3, m[2] + i / 9));
    for (size_t i = 0; i < world_edits.count; ++i) {
        int32_t n = world_edits.items[i].index;
        ok &= n >= 0 && n < WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS
            && world_get_block(n % WORLD_BLOCKS, n / WORLD_BLOCKS % CHUNK_SIZE, n / (WORLD_BLOCKS * CHUNK_SIZE))
               == world_edits.items[i].type;
    }
    return ok;
}

// Saving and loading, whether they work or fail, give back all the scratch memory they took.
static void check_scratch_empty(void) {
    CHECK_INT(arena_used(&scratch), 0);
    CHECK(arena_reserved(&scratch) <= SCRATCH_KEEP);
}

// --- Tests

static void test_edit_log(void) {
    fresh_game();
    CHECK_INT((int)world_edits.count, 0); // generation isn't an edit
    CHECK(world_write_block(100, 30, 100, AIR)); CHECK_INT((int)world_edits.count, 0);
    CHECK(!world_set_block(-1, 30, 100, AIR)); CHECK(!world_set_block(100, 64, 100, AIR));
    CHECK_INT((int)world_edits.count, 0);
    CHECK(world_set_block(100, 30, 101, LAMP));
    CHECK_INT((int)world_edits.count, 1);
    CHECK_INT(world_edits.items[0].index, LIGHT_INDEX(100, 30, 101)); CHECK_INT(world_edits.items[0].type, LAMP);
    world_generate(WORLD_SEED);
    CHECK_INT((int)world_edits.count, 0);
}

// gen_pinned is judged without a world, so it must agree with what generation really builds.
static void test_pinned(void) {
    fresh_game();
    int wrong = 0;
    for (int z = 0; z < WORLD_BLOCKS; ++z) for (int y = 0; y < CHUNK_SIZE; ++y) for (int x = 0; x < WORLD_BLOCKS; ++x) {
        block_type b = world_get_block(x, y, z);
        wrong += gen_pinned(x, y, z) != (b == BOUNDARY || block_is_machine(b));
    }
    CHECK_INT(wrong, 0);
}

static void test_round_trip(void) {
    fresh_game();
    world_set_block(256, 46, 256, LAMP); world_set_block(100, 30, 100, AIR); world_set_block(100, 30, 100, STONE);
    int at[3]; world_set_block(258, 45, 256, AIR); cache_drop(258, 45, 256, 4, at);
    game.credits = 321; game.stake = 7; game.tool_tier = 1; game.lamps = 2; game.has_lantern = true; game.fuel = 120; game.machine_owned = false;
    game.ladders = 4; game.held = HELD_LADDER;
    const ladder_plan bridge = plan(BRIDGE_X, 260, 50, 300, 2), wall = plan(LADDER_NZ, 130, 30, 120, 3);
    CHECK(ladder_place(&game, &bridge)); CHECK(ladder_place(&game, &wall)); CHECK_INT(game.ladders, 2);
    // Two beacons in colours 0 and 1, then the first one dug up and placed again: colour 0, at a new cell. One in hand.
    game.beacons = 3; game.held = HELD_BEACON;
    put_beacon(310, 41, 310); put_beacon(312, 41, 310);
    CHECK(beacon_take(&game, 310, 41, 310)); put_beacon(314, 41, 310);
    CHECK_INT(game.beacons, 1); CHECK_INT((int)placed_beacons.count, 2);
    game.has_blade = true; game.specters_left = 17; caches.items[0].specters = 3;
    CHECK(save_write(path, (vec3s){256, 44.501f, 259}, -90, 5));
    CHECK(!exists(tmp_path));

    world_generate(WORLD_SEED); game_new(&game); caches.count = 0; placed_beacons.count = 0;
    game.held = HELD_TOOL; // so that a loaded `held` can't be a leftover
    placed_beacon stale = { .pos = { 100, 30, 101 }, .colour = 4 };
    nob_da_append(&placed_beacons, stale);
    ladder_record leftover = { .start = { 100, 30, 101 }, .type = LADDER_NX, .length = 2 };
    nob_da_append(&placed_ladders, leftover);
    vec3s feet; float yaw, pitch;
    CHECK(save_read(path, &feet, &yaw, &pitch));
    // The colours are back as soon as save_read returns, which is what the first meshing reads.
    CHECK_INT(beacon_colour_at(314, 41, 310), 0); CHECK_INT(beacon_colour_at(312, 41, 310), 1);
    CHECK_INT(beacon_colour_at(310, 41, 310), -1); CHECK_INT(beacon_colour_at(100, 30, 101), -1);
    CHECK_INT((int)placed_beacons.count, 2); CHECK_INT(game.beacons, 1); CHECK_INT(game.held, HELD_BEACON);
    CHECK_INT(world_get_block(314, 41, 310), BEACON); CHECK_INT(world_get_block(312, 41, 310), BEACON);
    CHECK_INT(world_get_block(310, 41, 310), AIR); CHECK(beacons_consistent());
    CHECK_INT((int)placed_ladders.count, 2); // the other world's ladder is gone
    const ladder_record *w = ladder_at(130, 32, 120), *b = ladder_at(261, 50, 300);
    CHECK(w && w->type == LADDER_NZ && w->length == 3 && w->start[0] == 130 && w->start[1] == 30 && w->start[2] == 120);
    CHECK(b && b->type == BRIDGE_X && b->length == 2 && b->start[0] == 260 && b->start[1] == 50 && b->start[2] == 300);
    for (int i = 0; i < 3; ++i) CHECK_INT(world_get_block(130, 30 + i, 120), LADDER_NZ);
    for (int i = 0; i < 2; ++i) CHECK_INT(world_get_block(260 + i, 50, 300), BRIDGE_X);
    CHECK(ladders_consistent()); CHECK_INT(game.ladders, 2);
    CHECK(world_get_block(256, 46, 256) == LAMP); CHECK(world_get_block(100, 30, 100) == STONE);
    CHECK_INT(game.credits, 321); CHECK_INT(game.stake, 7); CHECK_INT(game.tool_tier, 1); CHECK_INT(game.lamps, 2);
    CHECK(game.has_lantern); CHECK_NEAR(game.fuel, 120, 1e-6);
    CHECK_NEAR(feet.x, 256, 1e-6); CHECK_NEAR(feet.y, 44.501f, 1e-6);
    CHECK_NEAR(feet.z, 259, 1e-6); CHECK_NEAR(yaw, -90, 1e-6); CHECK_NEAR(pitch, 5, 1e-6);
    CHECK_INT((int)caches.count, 1); CHECK_INT(caches.items[0].units, 4); CHECK_INT(caches.items[0].specters, 3);
    CHECK(game.has_blade); CHECK_INT(game.specters_left, 17);
    CHECK_INT(light_get(LIGHT_FIXED, 256, 46, 256), 14);

    game.credits = 999;
    file_image good = read_image(path), bad;
    write_image(path, good.bytes, good.size / 2); CHECK(refused());
    bad = good; bad.bytes[0] ^= 1; write_image(path, bad.bytes, bad.size); CHECK(refused());
    bad = good; bad.bytes[AT_VERSION] = 1; write_image(path, bad.bytes, bad.size);
    CHECK(!save_valid(path)); CHECK(refused()); // a version-1 save, otherwise whole
    bad = good; bad.bytes[AT_VERSION] = 6; write_image(path, bad.bytes, bad.size); CHECK(refused()); // from a later build
    bad = good; bad.bytes[AT_VERSION] = 4; write_image(path, bad.bytes, bad.size); CHECK(refused());
    bad = good; bad.bytes[AT_VERSION] = 3; write_image(path, bad.bytes, bad.size); CHECK(refused());
    bad = good; bad.bytes[AT_VERSION] = 2; write_image(path, bad.bytes, bad.size); CHECK(refused());
    write_image(path, NULL, 0); CHECK(refused());
    remove(path); CHECK(refused());
    CHECK_INT(game.credits, 999); CHECK(world_get_block(256, 46, 256) == LAMP);
    check_scratch_empty();
}

// A beacon in hand comes back as one, with its stock.
static void test_beacon_in_hand(void) {
    fresh_game();
    game.beacons = 1; game.held = HELD_BEACON;
    CHECK(save_write(path, (vec3s){256, 44.501f, 259}, -90, 5));
    game.held = HELD_LAMP; game.beacons = 0; // so that a loaded `held` can't be a leftover
    vec3s feet; float yaw, pitch;
    CHECK(save_read(path, &feet, &yaw, &pitch));
    CHECK(game.held == HELD_BEACON); CHECK_INT(game.beacons, 1); CHECK(game_valid(&game));
}

// What a file from before version 5 loads with: no blade, every specter left, and each cache's number for the saved stake.
static void check_no_specters_saved(void) {
    CHECK(!game.has_blade); CHECK_INT(game.specters_left, 60);
    for (size_t i = 0; i < caches.count; ++i) CHECK_INT(caches.items[i].specters, stake_bonus(game.stake));
}

// Files that earlier builds wrote, here and in the next tests. Never write either again: if these fail, players' saves
// are broken.
static void test_old_save(void) {
    ladder_game(); // what is there before the load must not show after it
    vec3s feet; float yaw, pitch;
    CHECK(save_read(FIXTURES "/version2.bin", &feet, &yaw, &pitch));
    CHECK_INT(game.credits, 321); CHECK_INT(world_edits.count, 5); CHECK_INT(caches.count, 2);
    CHECK_INT(world_get_block(256, 46, 256), LAMP); CHECK_INT(game.ladders, 0); CHECK_INT((int)placed_ladders.count, 0);
    CHECK_INT(game.beacons, 0); CHECK_INT((int)placed_beacons.count, 0);
    check_no_specters_saved();
    CHECK(state_is_valid(feet, yaw, pitch));
    const snapshot before = full_snapshot();
    CHECK(save_write(path, feet, yaw, pitch));
    file_image f = read_image(path);
    CHECK(memcmp(f.bytes, "CDSV\5\0\0\0", 8) == 0);
    CHECK(save_read(path, &feet, &yaw, &pitch));
    const snapshot after = full_snapshot();
    CHECK(same(&before, &after));
    CHECK_INT(game.beacons, 0); CHECK_INT((int)placed_beacons.count, 0);

    // What version 2 couldn't hold is refused in it, ladders above all.
    const file_image old = read_image(FIXTURES "/version2.bin");
    CHECK_INT(old.size, 139);
    CHECK_INT(old.bytes[V2_AT_EDITS + 3 * 5 + 4], LAMP);
    for (int b = LADDER_PX; b <= BRIDGE_Z; ++b) {
        f = old; f.bytes[V2_AT_EDITS + 3 * 5 + 4] = (uint8_t)b; write_image(path, f.bytes, f.size); CHECK(refused());
    }
    f = old; f.bytes[AT_HELD] = HELD_LADDER; write_image(path, f.bytes, f.size); CHECK(refused());
    f = old; f.bytes[AT_VERSION] = 3; write_image(path, f.bytes, f.size); CHECK(refused());
    // Nor can it hold a beacon: there is no stock or list, so one in hand or in the edits is refused.
    f = old; f.bytes[AT_HELD] = HELD_BEACON; write_image(path, f.bytes, f.size); CHECK(refused());
    f = old; f.bytes[V2_AT_EDITS + 3 * 5 + 4] = BEACON; write_image(path, f.bytes, f.size); CHECK(refused());
    f = old; f.size += 4; write_image(path, f.bytes, f.size); CHECK(refused()); // an empty list of ladders
}

static void test_version3_fixture(void) {
    fresh_game();
    vec3s feet; float yaw, pitch;
    CHECK(save_read(FIXTURES "/version3.bin", &feet, &yaw, &pitch));
    CHECK_INT(game.credits, 321); CHECK_INT(game.ladders, 2); CHECK_INT(game.held, HELD_LADDER);
    CHECK_INT(world_edits.count, 10); CHECK_INT(caches.count, 2); CHECK_INT((int)placed_ladders.count, 2);
    const ladder_record *wall = ladder_at(120, 32, 110), *bridge = ladder_at(200, 40, 311);
    CHECK(wall && wall->type == LADDER_PX && wall->start[1] == 30 && wall->length == 3);
    CHECK(bridge && bridge->type == BRIDGE_Z && bridge->start[2] == 310 && bridge->length == 2);
    CHECK_INT(game.beacons, 0); CHECK_INT((int)placed_beacons.count, 0);
    check_no_specters_saved();
    CHECK(state_is_valid(feet, yaw, pitch));
    const snapshot before = full_snapshot();
    // Saving writes version 5: the old file with the stock, an empty list of beacons, the blade, the count and a byte per
    // cache added.
    CHECK(save_write(path, feet, yaw, pitch));
    file_image old = read_image(FIXTURES "/version3.bin"), new = read_image(path);
    CHECK_INT(old.size, 200);
    CHECK(memcmp(new.bytes, "CDSV\5\0\0\0", 8) == 0); CHECK_INT((int)new.size, 200 + 4 + 4 + 5 + 2);
    CHECK(save_read(path, &feet, &yaw, &pitch));
    const snapshot after = full_snapshot();
    CHECK(same(&before, &after));

    // A version 3 file can't hold a beacon in hand, or a BEACON cell without an entry.
    file_image f = old;
    f.bytes[V3_AT_HELD] = HELD_BEACON; write_image(path, f.bytes, f.size); CHECK(refused());
    for (int i = 0; i < 10; ++i) { // the lamp: a BEACON in its place is an edit the stock and list can't account for
        uint8_t *type = old.bytes + V3_AT_EDITS + 5 * i + 4;
        if (*type != LAMP) continue;
        f = old; f.bytes[type - old.bytes] = BEACON; write_image(path, f.bytes, f.size); CHECK(refused());
    }
    f = old; f.bytes[AT_VERSION] = 4; write_image(path, f.bytes, f.size); CHECK(refused()); // no stock, no list
}

// Written once by the build that introduced version 4. Never write it again: if this fails, players' saves are broken.
static void test_version4_fixture(void) {
    ladder_game(); // leftovers
    vec3s feet; float yaw, pitch;
    CHECK(save_read(FIXTURES "/version4.bin", &feet, &yaw, &pitch));
    CHECK_INT(game.beacons, 3); CHECK_INT(game.held, HELD_BEACON); CHECK_INT(game.ladders, 2);
    CHECK_INT((int)placed_beacons.count, 2); CHECK_INT((int)caches.count, 2); CHECK_INT((int)placed_ladders.count, 2);
    CHECK_INT(beacon_colour_at(300, 41, 300), 0); CHECK_INT(beacon_colour_at(306, 41, 300), 3);
    CHECK_INT(world_get_block(300, 41, 300), BEACON); CHECK_INT(world_get_block(302, 41, 300), AIR);
    CHECK_INT(placed_beacons.items[0].colour, 0); CHECK_INT(placed_beacons.items[1].colour, 3);
    CHECK(beacons_consistent()); CHECK(state_is_valid(feet, yaw, pitch));
    check_no_specters_saved();
    const snapshot before = full_snapshot();
    CHECK(save_write(path, feet, yaw, pitch));
    const file_image old = read_image(FIXTURES "/version4.bin"), new = read_image(path);
    CHECK_INT((int)new.size, (int)old.size + 5 + 2); // the blade, the count and a byte per cache
    CHECK(save_read(path, &feet, &yaw, &pitch));
    const snapshot after = full_snapshot();
    CHECK(same(&before, &after));

    // A version 4 file read as version 5 is short of them.
    file_image f = old; f.bytes[AT_VERSION] = 5; write_image(path, f.bytes, f.size); CHECK(refused());
    CHECK_INT(old.bytes[V4_AT_EDITS - 4], 14);
}

// Written once by the build that introduced version 5. Never write it again: if this fails, players' saves are broken.
static void test_version5_fixture(void) {
    ladder_game(); // leftovers
    vec3s feet; float yaw, pitch;
    CHECK(save_read(FIXTURES "/version5.bin", &feet, &yaw, &pitch));
    CHECK(game.has_blade); CHECK_INT(game.specters_left, 17); CHECK_INT(game.stake, 7); CHECK_INT(game.credits, 321);
    CHECK_INT(game.beacons, 3); CHECK_INT(game.held, HELD_BEACON); CHECK_INT(game.ladders, 2);
    CHECK_INT((int)placed_beacons.count, 2); CHECK_INT((int)placed_ladders.count, 2); CHECK_INT((int)caches.count, 2);
    CHECK_INT(caches.items[0].pos[0], 258); CHECK_INT(caches.items[0].units, 4); CHECK_INT(caches.items[0].specters, 0);
    CHECK_INT(caches.items[1].pos[0], 90); CHECK_INT(caches.items[1].units, 9); CHECK_INT(caches.items[1].specters, 5);
    CHECK(state_is_valid(feet, yaw, pitch));
    CHECK(save_write(path, feet, yaw, pitch));
    const file_image old = read_image(FIXTURES "/version5.bin"), new = read_image(path);
    CHECK(old.size == new.size && memcmp(old.bytes, new.bytes, old.size) == 0);

    for (size_t size = 0; size < old.size; ++size) { write_image(path, old.bytes, size); CHECK(refused()); }
}

// The bytes themselves, so that a change of format can't go unnoticed.
static void test_format(void) {
    beacon_game();
    game.has_blade = true; game.specters_left = 17; caches.items[0].specters = 2; caches.items[1].specters = 4;
    CHECK(save_write(path, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    file_image f = read_image(path);
    const uint8_t *b = f.bytes;
    CHECK(memcmp(b, "CDSV\5\0\0\0", 8) == 0); CHECK_INT(get32(b + AT_SEED), WORLD_SEED);
    CHECK_INT(get32(b + AT_CREDITS), 321); CHECK_INT(get32(b + AT_STAKE), 7); CHECK_INT(get32(b + AT_TOOL), 1);
    CHECK_INT(b[AT_LANTERN], 1); CHECK_INT(get32(b + AT_PACK), 1); CHECK_INT(get32(b + AT_LAMPS), 2);
    CHECK_INT(get32(b + AT_HELD), HELD_BEACON);
    CHECK_INT(get32(b + AT_LADDERS), 2); CHECK_INT(get32(b + AT_BEACONS), 3);
    CHECK_INT(b[AT_BLADE], 1); CHECK_INT(get32(b + AT_SPECTERS), 17);
    CHECK_INT(get32(b + AT_CARRIED), 13); CHECK_INT(get32(b + AT_FUEL), float_bits(33.5f));
    CHECK_INT(get32(b + AT_DARK), float_bits(0.75f)); CHECK_INT(b[AT_OWNED], 0);
    CHECK_INT(get32(b + AT_TIME), float_bits(12.25f)); CHECK_INT(get32(b + AT_FEET + 8), float_bits(259));
    CHECK_INT(get32(b + AT_YAW), float_bits(-90)); CHECK_INT(get32(b + AT_PITCH), float_bits(5));
    // Ten edits of the ladder game, and the four cells of the beacons, one entry per cell however often it changed.
    const int n_edits = (int)get32(b + AT_N_EDITS);
    CHECK_INT(n_edits, 14);
    for (int i = 0; i < n_edits; ++i) {
        int32_t n = (int32_t)get32(b + AT_EDITS + 5 * i);
        CHECK_INT(b[AT_EDITS + 5 * i + 4],
                world_get_block(n % WORLD_BLOCKS, n / WORLD_BLOCKS % CHUNK_SIZE, n / (WORLD_BLOCKS * CHUNK_SIZE)));
    }
    const uint8_t *n_caches = b + AT_EDITS + n_edits * 5, *n_ladders = n_caches + 4 + 2 * CACHE_BYTES;
    const uint8_t *n_beacons = n_ladders + 4 + 2 * RECORD_BYTES;
    CHECK_INT(get32(n_caches), 2); CHECK_INT(get32(n_ladders), 2); CHECK_INT(get32(n_beacons), 2);
    CHECK_INT(n_caches[4 + 16], 2); CHECK_INT(n_caches[4 + CACHE_BYTES + 16], 4); // in the order of the edits
    const uint8_t ladders[2 * RECORD_BYTES] = { // x, y, z, type, length: in order of the first cell, not of placing
        120, 0, 0, 0,  30, 0, 0, 0,  110, 0, 0, 0,  14, 3,
        200, 0, 0, 0,  40, 0, 0, 0,  54, 1, 0, 0,   19, 2,
    };
    CHECK(memcmp(n_ladders + 4, ladders, sizeof ladders) == 0);
    const uint8_t beacons[2 * BEACON_BYTES] = { // x, y, z, colour: in the order of the list, which is the order of placing
        0x2C, 1, 0, 0,  41, 0, 0, 0,  0x2C, 1, 0, 0,  0,
        0x32, 1, 0, 0,  41, 0, 0, 0,  0x2C, 1, 0, 0,  3,
    };
    CHECK(memcmp(n_beacons + 4, beacons, sizeof beacons) == 0);
    CHECK_INT((int)f.size, (int)(n_beacons - b) + 4 + (int)sizeof beacons);
}

// Loading gives back exactly the saved game, and saving that again gives the same file.
static void check_exact(vec3s feet, float yaw, float pitch) {
    snapshot saved = full_snapshot();
    CHECK(save_write(path, feet, yaw, pitch));
    file_image first = read_image(path);

    // The game goes on before the load, leaving leftovers of every kind.
    int at[3];
    change(300, 40, 300, AIR); cache_drop(300, 40, 300, 50, at); change(301, 40, 300, LAMP);
    game.ladders = 9;
    const ladder_plan late = plan(LADDER_NX, 302, 40, 300, 4); CHECK(ladder_place(&game, &late));
    game.credits = 5; game.stake = 100; game.machine_owned = true; game.dark = 0.1f;

    vec3s f; float y, p;
    CHECK(save_read(path, &f, &y, &p));
    CHECK(memcmp(&f, &feet, sizeof f) == 0); CHECK(y == yaw); CHECK(p == pitch);
    snapshot loaded = full_snapshot();
    CHECK(loaded.blocks == saved.blocks); CHECK(loaded.light == saved.light);
    CHECK(same_game(&loaded.game, &saved.game)); CHECK_INT((int)loaded.n_caches, (int)saved.n_caches);
    CHECK(loaded.ladders == saved.ladders); CHECK_INT((int)loaded.n_ladders, (int)saved.n_ladders);
    CHECK_INT(loaded.seed, saved.seed);
    CHECK(state_is_valid(f, y, p));

    CHECK(save_write(path, f, y, p));
    file_image second = read_image(path);
    CHECK(first.size == second.size && memcmp(first.bytes, second.bytes, first.size) == 0);
}

static void test_exact_state(void) {
    const vec3s feet = { 123.456f, 30.501f, 400.75f };
    small_game(); check_exact(feet, 725.5f, -88.9f);
    ladder_game(); check_exact(feet, 0, 0);
    beacon_game(); check_exact(feet, 0, 0);
    game.fuel = 0; game.dark = 0.31f; check_exact(feet, -1234.5f, 0); // in the dark, lamp out
    game.fuel = 0; game.dark = 1; check_exact(feet, 0, 0);
    game.credits = INT32_MAX; game.stake = 100; game.machine_owned = true; game.tool_tier = 2;
    game.pack_tier = 3; game.carried = 60; game.lamps = game.ladders = INT32_MAX; game.fuel = game_fuel_max(&game);
    check_exact(feet, 0, 89);
    fresh_game(); check_exact(world_spawn_point(), -90, 0); // nothing edited yet
    world_generate(99); light_rebuild_all(); check_exact(feet, 0, 0); // another seed
}

// Edits made after a load join the loaded ones in the next save.
static void test_play_on(void) {
    small_game();
    const vec3s feet = { 256, 44.501f, 256 };
    vec3s f; float y, p;
    CHECK(save_write(path, feet, 0, 0)); CHECK(save_read(path, &f, &y, &p));
    CHECK_INT(cache_take(258, 45, 256, 100), 4);
    change(256, 46, 256, AIR); change(257, 46, 256, LAMP);
    check_exact(feet, 0, 0);
    CHECK(world_get_block(256, 46, 256) == AIR); CHECK(world_get_block(257, 46, 256) == LAMP);
    CHECK(world_get_block(258, 45, 256) == AIR); CHECK(world_get_block(90, 20, 300) == CACHE);
    CHECK_INT((int)caches.count, 1); CHECK(world_get_block(64, 10, 63) == AIR);

    // Loaded ladders can be taken, also after one that was placed since.
    ladder_game();
    CHECK(save_write(path, feet, 0, 0)); CHECK(save_read(path, &f, &y, &p));
    const ladder_plan upper = plan(LADDER_PX, 120, 33, 110, 1); // on top of the loaded one
    CHECK(ladder_place(&game, &upper)); CHECK(ladder_take(&game, 120, 31, 110)); CHECK_INT(game.ladders, 2);
    check_exact(feet, 0, 0);
    CHECK_INT((int)placed_ladders.count, 2); CHECK(world_get_block(120, 32, 110) == AIR);
    CHECK(world_get_block(120, 33, 110) == LADDER_PX);

    // Loaded beacons can be taken, and a new one takes the lowest free colour.
    beacon_game();
    CHECK(save_write(path, feet, 0, 0)); CHECK(save_read(path, &f, &y, &p));
    CHECK(beacon_take(&game, 300, 41, 300)); CHECK_INT(game.beacons, 4);
    put_beacon(320, 41, 320); CHECK_INT(beacon_colour_at(320, 41, 320), 0);
    put_beacon(322, 41, 320); CHECK_INT(beacon_colour_at(322, 41, 320), 1);
    check_exact(feet, 0, 0);
    CHECK_INT((int)placed_beacons.count, 3); CHECK_INT(beacon_colour_at(306, 41, 300), 3);
}

// More bytes than one ordinary scratch block holds.
static void test_large_save(void) {
    fresh_game();
    for (int z = 100; z < 190; ++z) for (int y = 10; y < 50; ++y) for (int x = 40; x < 100; ++x) world_set_block(x, y, z, AIR);
    light_rebuild_all();
    snapshot saved = full_snapshot();
    vec3s f; float y, p;
    CHECK(save_write(path, (vec3s){ 60, 20, 120 }, 0, 0));
    CHECK(save_read(path, &f, &y, &p));
    snapshot loaded = full_snapshot();
    CHECK(loaded.blocks == saved.blocks && loaded.light == saved.light);
    CHECK_INT((int)world_edits.count, 90 * 40 * 60);

    // The most ladders that so many edits can hold. Comparing every record with every other would take minutes here.
    for (int z = 100; z < 190; ++z) for (int y = 10; y < 50; ++y) for (int x = 40; x < 100; ++x) {
        const ladder_record r = { .start = { x, y, z }, .type = LADDER_NX, .length = 1 };
        world_set_block(x, y, z, LADDER_NX);
        nob_da_append(&placed_ladders, r);
    }
    saved = full_snapshot();
    CHECK(save_write(path, (vec3s){ 60, 20, 120 }, 0, 0));
    CHECK(save_read(path, &f, &y, &p));
    loaded = full_snapshot();
    CHECK(loaded.blocks == saved.blocks && loaded.light == saved.light && loaded.ladders == saved.ladders);
    CHECK_INT((int)placed_ladders.count, 90 * 40 * 60);
    check_scratch_empty();
}

// One rule at a time: a single field set to a value that breaks it, or sits just inside it.
static void test_rules(void) {
    small_game();
    CHECK(save_write(path, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    const file_image good = read_image(path);
    const size_t last_edit = AT_EDITS + 4 * 5, n_caches = AT_EDITS + 25, cache = n_caches + 4;
    // The edits are in order of index, so by z first, then y. The moves below keep that order,
    // because breaking it is an error of its own.
    const size_t stone_edit = AT_EDITS + 5, near_cache_edit = AT_EDITS + 2 * 5, lamp_edit = AT_EDITS + 3 * 5;
    CHECK_INT(get32(good.bytes + stone_edit), LIGHT_INDEX(100, 30, 100));
    CHECK_INT(get32(good.bytes + lamp_edit), LIGHT_INDEX(256, 46, 256));
    CHECK_INT(good.bytes[near_cache_edit + 4], CACHE); CHECK_INT(good.bytes[last_edit + 4], CACHE);

    const uint32_t nan = 0x7FC00000u, inf = 0x7F800000u;
    const struct { size_t at; uint32_t value; bool ok; } set[] = {
        { AT_CREDITS, -1u, 0 }, { AT_CREDITS, 0, 1 },
        { AT_STAKE, -1u, 0 }, { AT_STAKE, 101, 0 }, { AT_STAKE, 99, 1 }, { AT_STAKE, 100, 0 }, // not marked as owned
        { AT_TOOL, -1u, 0 }, { AT_TOOL, 3, 0 }, { AT_TOOL, 2, 1 },
        { AT_PACK, -1u, 0 }, { AT_PACK, 4, 0 }, { AT_PACK, 3, 1 }, { AT_PACK, 0, 0 }, // carries 13 of 10
        { AT_LAMPS, -1u, 0 }, { AT_LAMPS, 0, 0 }, { AT_LAMPS, 1, 1 }, // one is in hand
        { AT_HELD, -1u, 0 }, { AT_HELD, 2, 1 }, { AT_HELD, 3, 0 }, /* a beacon in hand, with none in stock */ { AT_HELD, 4, 0 }, { AT_HELD, 0x101, 0 }, { AT_HELD, 0, 1 },
        { AT_LADDERS, -1u, 0 }, { AT_LADDERS, 0, 1 }, { AT_LADDERS, INT32_MAX, 1 },
        { AT_BEACONS, -1u, 0 }, { AT_BEACONS, 0, 1 }, { AT_BEACONS, INT32_MAX, 1 }, { AT_BEACONS, 0x80000000u, 0 },
        { AT_SPECTERS, -1u, 0 }, { AT_SPECTERS, 61, 0 }, { AT_SPECTERS, 60, 1 }, { AT_SPECTERS, 0, 1 },
        { AT_CARRIED, -1u, 0 }, { AT_CARRIED, 20, 1 }, { AT_CARRIED, 21, 0 },
        { AT_FUEL, float_bits(-1), 0 }, { AT_FUEL, float_bits(300), 1 }, { AT_FUEL, float_bits(300.5f), 0 },
        { AT_FUEL, nan, 0 }, { AT_FUEL, inf, 0 }, { AT_FUEL, 0, 1 },
        { AT_DARK, float_bits(-0.1f), 0 }, { AT_DARK, float_bits(1.1f), 0 }, { AT_DARK, nan, 0 },
        { AT_TIME, nan, 0 }, { AT_TIME, inf, 0 }, { AT_TIME, float_bits(-1), 0 }, { AT_TIME, float_bits(3e38f), 0 },
        { AT_FEET, nan, 0 }, { AT_FEET, float_bits(-0.6f), 0 }, { AT_FEET, float_bits(511.6f), 0 },
        { AT_FEET, float_bits(1e30f), 0 }, { AT_FEET, float_bits(511.4f), 1 },
        { AT_FEET + 4, float_bits(-1), 0 }, { AT_FEET + 4, float_bits(63.5f), 0 }, { AT_FEET + 4, inf, 0 },
        { AT_FEET + 8, float_bits(512), 0 }, { AT_FEET + 8, nan, 0 },
        { AT_YAW, nan, 0 }, { AT_YAW, inf, 0 }, { AT_PITCH, nan, 0 }, { AT_PITCH, inf | 0x80000000u, 0 },
        { AT_N_EDITS, 4, 0 }, { AT_N_EDITS, 6, 0 }, { AT_N_EDITS, 0, 0 }, { AT_N_EDITS, -1u, 0 },
        { AT_N_EDITS, 0x33333334u, 0 }, { AT_N_EDITS, 0x80000000u, 0 }, // times 5 wraps round in 32 bits
        { n_caches, 1, 0 }, { n_caches, 3, 0 }, { n_caches, -1u, 0 }, { n_caches, 0x10000002u, 0 }, // times 17 wraps to 34
        { lamp_edit, -1u, 0 }, { lamp_edit, WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS, 0 },
        { lamp_edit, LIGHT_INDEX(250, 46, 260), 1 }, // then boundary cells
        { lamp_edit, LIGHT_INDEX(250, 0, 260), 0 }, { lamp_edit, LIGHT_INDEX(250, 63, 260), 0 },
        { lamp_edit, LIGHT_INDEX(0, 30, 260), 0 }, { lamp_edit, LIGHT_INDEX(511, 30, 260), 0 },
        { AT_EDITS, LIGHT_INDEX(250, 30, 0), 0 }, { AT_EDITS, LIGHT_INDEX(250, 30, 1), 1 },
        { AT_EDITS, LIGHT_INDEX(101, 30, 100), 0 }, // out of order
        { stone_edit, LIGHT_INDEX(255, 45, 250), 0 }, { stone_edit, LIGHT_INDEX(256, 46, 251), 0 }, // machine
        { stone_edit, LIGHT_INDEX(257, 47, 252), 0 }, { stone_edit, LIGHT_INDEX(258, 47, 252), 1 },
        { stone_edit, LIGHT_INDEX(254, 45, 250), 1 }, { stone_edit, LIGHT_INDEX(256, 48, 252), 1 },
        { stone_edit, LIGHT_INDEX(64, 10, 63), 0 }, // the same cell twice
        { cache, 259, 0 }, { cache, -1u, 0 }, { cache, 90, 0 }, { cache + 4, 64, 0 }, { cache + 8, 512, 0 },
        { cache + 12, 0, 0 }, { cache + 12, -4u, 0 }, { cache + 12, 1000, 1 },
    };
    for (size_t i = 0; i < sizeof set / sizeof *set; ++i) {
        file_image f = good;
        put32(f.bytes + set[i].at, set[i].value);
        write_image(path, f.bytes, f.size);
        bool ok = save_valid(path);
        if (ok != set[i].ok) printf("rule %zu: offset %zu = 0x%08x\n", i, set[i].at, set[i].value);
        CHECK(ok == set[i].ok);
        if (!set[i].ok) CHECK(refused());
    }

    const struct { size_t at; uint8_t value; bool ok; } set8[] = {
        { AT_OWNED, 1, 0 }, { AT_OWNED, 2, 0 }, { AT_OWNED, 0xFF, 0 },
        { AT_LANTERN, 0, 0 }, { AT_LANTERN, 2, 0 }, { AT_LANTERN, 0xFF, 0 }, // 0: fuel without a lantern
        { AT_BLADE, 1, 1 }, { AT_BLADE, 2, 0 }, { AT_BLADE, 0xFF, 0 },
        { cache + 16, 5, 1 }, { cache + 16, 6, 0 }, { cache + 16, 0xFF, 0 },
        { lamp_edit + 4, AIR, 1 }, { lamp_edit + 4, AGATE_SOFT, 1 }, { lamp_edit + 4, AGATE_HARD, 1 }, { lamp_edit + 4, BLOCK_COUNT, 0 }, { lamp_edit + 4, 0xFF, 0 },
        { lamp_edit + 4, BOUNDARY, 0 }, { lamp_edit + 4, MACHINE_BODY, 0 }, { lamp_edit + 4, MACHINE_KEYS, 0 },
        { lamp_edit + 4, CACHE, 0 }, { lamp_edit + 4, LADDER_PX, 0 }, { lamp_edit + 4, BRIDGE_Z, 0 }, { last_edit + 4, AIR, 0 }, // a block without its entry, and the reverse
    };
    for (size_t i = 0; i < sizeof set8 / sizeof *set8; ++i) {
        file_image f = good;
        f.bytes[set8[i].at] = set8[i].value;
        write_image(path, f.bytes, f.size);
        bool ok = save_valid(path);
        if (ok != set8[i].ok) printf("byte rule %zu\n", i);
        CHECK(ok == set8[i].ok);
        if (!set8[i].ok) CHECK(refused());
    }

    file_image f = good;
    put32(f.bytes + AT_STAKE, 100); f.bytes[AT_OWNED] = 1;
    write_image(path, f.bytes, f.size); CHECK(save_valid(path));
    // Both entries name the same cache block.
    f = good; memcpy(f.bytes + cache + CACHE_BYTES, f.bytes + cache, 12);
    write_image(path, f.bytes, f.size); CHECK(refused());
    // Coordinates outside the world that add up to the right index.
    f = good; put32(f.bytes + cache, 258 + WORLD_BLOCKS); put32(f.bytes + cache + 4, 44);
    write_image(path, f.bytes, f.size); CHECK(refused());
    f = good; f.size += 1; // a trailing byte
    write_image(path, f.bytes, f.size); CHECK(refused());
}

// The ladder_game's edits with other lists of ladders. The cells are three of LADDER_PX and two of BRIDGE_Z.
static void test_ladder_rules(void) {
    ladder_game();
    CHECK(save_write(path, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    const file_image good = read_image(path);
    const snapshot before = full_snapshot();
    const size_t n_ladders = AT_EDITS + 10 * 5 + 4 + 2 * CACHE_BYTES;

    #define WALL { 120, 30, 110, LADDER_PX, 3 }
    #define BRIDGE { 200, 40, 310, BRIDGE_Z, 2 }
    const struct { bool ok; int n; struct { int32_t x, y, z; uint8_t type, length; } r[3]; } lists[] = {
        { 1, 2, { WALL, BRIDGE } },
        { 1, 3, { { 120, 30, 110, LADDER_PX, 1 }, { 120, 31, 110, LADDER_PX, 2 }, BRIDGE } }, // one on top of the other
        { 0, 2, { BRIDGE, WALL } }, // out of order
        { 0, 0, {{0}} }, { 0, 1, { WALL } }, { 0, 1, { BRIDGE } }, // cells that no record covers
        { 0, 3, { WALL, WALL, BRIDGE } }, { 0, 3, { WALL, BRIDGE, BRIDGE } },
        { 0, 3, { { 120, 30, 110, LADDER_PX, 2 }, { 120, 31, 110, LADDER_PX, 2 }, BRIDGE } }, // a cell in two records
        { 0, 3, { { 120, 30, 110, LADDER_PX, 2 }, { 120, 31, 110, LADDER_PX, 1 }, BRIDGE } }, // and as many as there are cells
        { 0, 2, { { 120, 30, 110, LADDER_PX, 0 }, BRIDGE } }, { 0, 2, { { 120, 30, 110, LADDER_PX, 9 }, BRIDGE } },
        { 0, 2, { { 120, 30, 110, LADDER_PX, 255 }, BRIDGE } }, { 0, 3, { { 120, 30, 110, LADDER_PX, 0 }, WALL, BRIDGE } },
        { 0, 2, { { 120, 30, 110, LADDER_PX, 2 }, BRIDGE } }, { 0, 2, { { 120, 30, 110, LADDER_PX, 4 }, BRIDGE } },
        { 0, 2, { { 120, 31, 110, LADDER_PX, 3 }, BRIDGE } }, { 0, 2, { { 120, 29, 110, LADDER_PX, 3 }, BRIDGE } },
        { 0, 2, { { 120, 30, 110, LADDER_NX, 3 }, BRIDGE } }, { 0, 2, { WALL, { 200, 40, 310, BRIDGE_X, 2 } } },
        { 0, 2, { { 120, 30, 110, STONE, 3 }, BRIDGE } }, { 0, 2, { { 120, 30, 110, 0xFF, 3 }, BRIDGE } },
        { 0, 3, { { 100, 30, 100, STONE, 1 }, WALL, BRIDGE } }, // an edit of that type, but no ladder
        { 0, 3, { { 100, 30, 100, LADDER_PX, 1 }, WALL, BRIDGE } },
        // Outside the world, in whole or in part. The first two add up to the right index.
        { 0, 2, { { 120 + WORLD_BLOCKS, 29, 110, LADDER_PX, 3 }, BRIDGE } },
        { 0, 2, { { 120, 30 + CHUNK_SIZE, 109, LADDER_PX, 3 }, BRIDGE } },
        { 0, 2, { { -1, 30, 110, LADDER_PX, 3 }, BRIDGE } }, { 0, 2, { { 120, -1, 110, LADDER_PX, 3 }, BRIDGE } },
        { 0, 3, { WALL, BRIDGE, { 200, 62, 311, LADDER_PX, 3 } } }, { 0, 3, { WALL, BRIDGE, { 200, 40, 511, BRIDGE_Z, 2 } } },
        { 0, 3, { WALL, BRIDGE, { 511, 40, 400, BRIDGE_X, 8 } } },
        { 0, 2, { { 120, INT32_MAX, 110, LADDER_PX, 3 }, BRIDGE } }, { 0, 2, { { 120, INT32_MIN, 110, LADDER_PX, 3 }, BRIDGE } },
        { 0, 2, { WALL, { 200, 40, INT32_MAX, BRIDGE_Z, 2 } } }, { 0, 2, { { INT32_MIN, 30, 110, LADDER_PX, 3 }, BRIDGE } },
    };
    #undef WALL
    #undef BRIDGE
    for (size_t i = 0; i < sizeof lists / sizeof *lists; ++i) {
        file_image f = good;
        uint8_t *at = f.bytes + n_ladders;
        put32(at, lists[i].n);
        at += 4;
        for (int k = 0; k < lists[i].n; ++k, at += RECORD_BYTES) {
            put32(at, lists[i].r[k].x); put32(at + 4, lists[i].r[k].y); put32(at + 8, lists[i].r[k].z);
            at[12] = lists[i].r[k].type; at[13] = lists[i].r[k].length;
        }
        put32(at, 0); at += 4; // no beacons
        f.size = at - f.bytes;
        write_image(path, f.bytes, f.size);
        if (save_valid(path) != lists[i].ok) printf("ladder list %zu\n", i);
        CHECK(save_valid(path) == lists[i].ok);
        if (!lists[i].ok) CHECK(refused());
    }

    // Counts that don't fit the file. 0x80000002 times 14 wraps round to the right size in 32 bits.
    const uint32_t counts[] = { 1, 3, 0x80000002u, 0x12492493u, 0x7FFFFFFFu, -1u };
    for (size_t i = 0; i < sizeof counts / sizeof *counts; ++i) {
        file_image f = good;
        put32(f.bytes + n_ladders, counts[i]);
        write_image(path, f.bytes, f.size); CHECK(refused());
    }
    for (size_t cut = 1; cut <= 4 + 2 * RECORD_BYTES + 4; ++cut) { write_image(path, good.bytes, good.size - cut); CHECK(refused()); }

    // A ladder in hand without one in stock, and a ladder's cell that holds something else.
    file_image f = good;
    put32(f.bytes + AT_LADDERS, 0); write_image(path, f.bytes, f.size); CHECK(refused());
    for (int i = 0; i < 10; ++i) {
        if (!block_is_ladder(good.bytes[AT_EDITS + 5 * i + 4])) continue;
        f = good; f.bytes[AT_EDITS + 5 * i + 4] = STONE; write_image(path, f.bytes, f.size); CHECK(refused());
    }
    const snapshot after = full_snapshot();
    CHECK(same(&before, &after));
    check_scratch_empty();
}

// Lists of beacons that don't match the edits and the stock. The good file has them in colours 0 and 3.
static void test_beacon_rules(void) {
    beacon_game();
    CHECK(save_write(path, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    const file_image good = read_image(path);
    const snapshot before = full_snapshot();
    const size_t n_edits = get32(good.bytes + AT_N_EDITS), n_beacons = AT_EDITS + n_edits * 5 + 4 + 2 * CACHE_BYTES + 4 + 2 * RECORD_BYTES;
    CHECK_INT(get32(good.bytes + n_beacons), 2);
    const size_t first = n_beacons + 4, second = first + BEACON_BYTES; // entries; the colour is the 13th byte
    file_image f;

    #define REFUSE() do { write_image(path, f.bytes, f.size); CHECK(!save_valid(path)); CHECK(refused()); } while (0)
    f = good; f.bytes[second + 12] = 6; REFUSE(); // a colour the table doesn't have
    f = good; f.bytes[second + 12] = 255; REFUSE();
    f = good; f.bytes[second + 12] = 0; REFUSE(); // the same colour twice
    f = good; put32(f.bytes + second + 4, 42); REFUSE(); // an entry whose cell isn't a BEACON
    f = good; memcpy(f.bytes + second, f.bytes + first, 12); REFUSE(); // two entries for one cell
    f = good; put32(f.bytes + second, -1u); REFUSE(); // outside the world
    f = good; put32(f.bytes + second + 4, INT32_MAX); REFUSE();
    // A BEACON cell with no entry: the second entry is cut, and the count with it.
    f = good; put32(f.bytes + n_beacons, 1); f.size -= BEACON_BYTES; REFUSE();
    f = good; put32(f.bytes + n_beacons, 0); f.size -= 2 * BEACON_BYTES; REFUSE();
    f = good; put32(f.bytes + n_beacons, 3); REFUSE(); // a count the file doesn't hold
    f = good; put32(f.bytes + n_beacons, -1u); REFUSE();
    f = good; put32(f.bytes + n_beacons, 0x13B13B14u); REFUSE(); // times 13 wraps round in 32 bits
    f = good; f.bytes[AT_VERSION] = 6; REFUSE();
    f = good; put32(f.bytes + AT_BEACONS, 0); REFUSE(); // a beacon in hand with none in stock
    // An edit that is a BEACON with no entry, though the list is whole: the first edit, the dug cell at (64,10,63), becomes one.
    f = good; f.bytes[AT_EDITS + 4] = BEACON; REFUSE();
    // Seven entries. The table has six colours, so the extra ones are refused whatever they name.
    f = good;
    f.size = n_beacons + 4 + 7 * BEACON_BYTES;
    put32(f.bytes + n_beacons, 7);
    for (int i = 2; i < 7; ++i) {
        uint8_t *e = f.bytes + n_beacons + 4 + i * BEACON_BYTES;
        memcpy(e, f.bytes + first, BEACON_BYTES); e[12] = (uint8_t)i;
    }
    REFUSE();
    #undef REFUSE

    // The same two entries in the other order are the same game: the list order is the file's.
    f = good;
    memcpy(f.bytes + first, good.bytes + second, BEACON_BYTES); memcpy(f.bytes + second, good.bytes + first, BEACON_BYTES);
    write_image(path, f.bytes, f.size); CHECK(save_valid(path));
    vec3s feet; float yaw, pitch;
    CHECK(save_read(path, &feet, &yaw, &pitch)); CHECK_INT(placed_beacons.items[0].colour, 3);
    CHECK(beacons_consistent());

    beacon_game(); // the game as it was before
    const snapshot after = full_snapshot();
    CHECK(same(&before, &after));
    check_scratch_empty();
}

// Damages a small valid save in every place: each must be refused without a trace, or load into a valid game.
static void test_damage(bool load_all) {
    beacon_game();
    CHECK(save_write(path, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    const file_image good = read_image(path);
    const snapshot before = full_snapshot();
    static file_image passed[4096]; // damaged files that are still valid saves
    size_t n_passed = 0, n_refused = 0;

    for (size_t size = 0; size < good.size; ++size) {
        write_image(path, good.bytes, size);
        if (!refused()) { printf("cut to %zu bytes\n", size); CHECK(false); }
    }
    for (size_t at = 0; at < good.size; ++at) {
        const uint8_t old = good.bytes[at];
        const uint8_t values[] = { 0x00, 0xFF, 0x7F, 0x80, old ^ 1, old ^ 0x40, old + 1, old - 1 };
        for (size_t v = 0; v < sizeof values; ++v) {
            if (values[v] == old) continue;
            file_image f = good;
            f.bytes[at] = values[v];
            write_image(path, f.bytes, f.size);
            if (save_valid(path)) {
                CHECK(n_passed < sizeof passed / sizeof *passed);
                passed[n_passed++] = f;
            } else {
                ++n_refused;
                if (!refused()) { printf("byte %zu = 0x%02x\n", at, values[v]); CHECK(false); }
            }
        }
    }
    const snapshot after = full_snapshot();
    CHECK(same(&before, &after));
    CHECK(n_refused > 100); CHECK(n_passed > 100);

    // Loading regenerates the world, so a normal run loads only a few, spread over the file.
    const size_t step = load_all ? 1 : n_passed / 4 + 1;
    for (size_t i = 0; i < n_passed; i += step) {
        write_image(path, passed[i].bytes, passed[i].size);
        vec3s feet; float yaw, pitch;
        bool ok = save_read(path, &feet, &yaw, &pitch) && state_is_valid(feet, yaw, pitch);
        if (!ok) printf("valid damaged file %zu\n", i);
        CHECK(ok);
    }
    printf("damage: %zu cut short, %zu refused, %zu still valid\n", good.size, n_refused, n_passed);
    check_scratch_empty();
}

// Whatever stops a save, the one already there stays, and no temporary file does.
static void test_write_failures(void) {
    const vec3s feet = { 256, 44.501f, 256 };
    ladder_game();
    CHECK(save_write(path, feet, -90, 5));
    const file_image good = read_image(path);
    #define CHECK_KEPT() do { \
        file_image now = read_image(path); \
        CHECK(now.size == good.size && memcmp(now.bytes, good.bytes, good.size) == 0); \
        CHECK(!exists(tmp_path)); \
    } while (0)

    game.credits = 1;

    // A full disk, as far as the program can tell. The second save is too big for one buffer.
    struct rlimit old, small;
    getrlimit(RLIMIT_FSIZE, &old);
    small = old; small.rlim_cur = 64;
    signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &small);
    bool wrote = save_write(path, feet, -90, 5);
    setrlimit(RLIMIT_FSIZE, &old);
    CHECK(!wrote); CHECK_KEPT();
    for (int z = 100; z < 120; ++z) for (int x = 100; x < 200; ++x) world_set_block(x, 35, z, AIR);
    setrlimit(RLIMIT_FSIZE, &small);
    wrote = save_write(path, feet, -90, 5);
    setrlimit(RLIMIT_FSIZE, &old);
    CHECK(!wrote); CHECK_KEPT();

    // Nothing but the disk was in the way.
    char other[700];
    snprintf(other, sizeof other, "%s/other.bin", dir);
    CHECK(save_write(other, feet, -90, 5)); remove(other);

    // A folder that can't be written to, and one that isn't there.
    chmod(dir, 0500); wrote = save_write(path, feet, -90, 5); chmod(dir, 0700);
    if (geteuid() != 0) { CHECK(!wrote); CHECK_KEPT(); }
    char missing[700];
    snprintf(missing, sizeof missing, "%s/missing/save.bin", dir);
    CHECK(!save_write(missing, feet, 0, 0)); CHECK(!exists(missing));

    // The last step, the rename, fails: the target is a folder.
    char folder[700], folder_tmp[710];
    snprintf(folder, sizeof folder, "%s/folder", dir);
    snprintf(folder_tmp, sizeof folder_tmp, "%s.tmp", folder);
    CHECK(mkdir(folder, 0700) == 0);
    CHECK(!save_write(folder, feet, 0, 0)); CHECK(exists(folder)); CHECK(!exists(folder_tmp));
    vec3s f; float y, p;
    CHECK(!save_read(folder, &f, &y, &p));
    rmdir(folder);

    // A state that couldn't be loaded again never replaces a save that can.
    game.fuel = NAN; CHECK(!save_write(path, feet, -90, 5)); CHECK_KEPT();
    game.fuel = 1; CHECK(!save_write(path, (vec3s){ 256, -3, 256 }, -90, 5)); CHECK_KEPT();
    --placed_ladders.count; CHECK(!save_write(path, feet, -90, 5)); CHECK_KEPT(); ++placed_ladders.count;
    game.ladders = 0; CHECK(!save_write(path, feet, -90, 5)); CHECK_KEPT(); game.ladders = 2; // one is in hand
    caches.count = 0; CHECK(!save_write(path, feet, -90, 5)); CHECK_KEPT();

    // What an interrupted save leaves behind is ignored by loading and replaced by the next save.
    write_image(tmp_path, "CDSV\3", 5);
    CHECK(save_read(path, &f, &y, &p)); CHECK_INT(game.credits, 321);
    CHECK(exists(tmp_path));
    CHECK(save_write(path, feet, -90, 5)); CHECK_KEPT();
    check_scratch_empty();
}

// Writes the fixture of version 3. It refuses to write one anew, see test_old_save.
static int make_version3(const char *to) {
    if (exists(to)) { fprintf(stderr, "%s exists already, and fixtures are never written anew\n", to); return 1; }
    light_init();
    ladder_game();
    CHECK(save_write(to, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    PROBE_END();
}

// Writes the fixture of version 4, the same way.
static int make_version4(const char *to) {
    if (exists(to)) { fprintf(stderr, "%s exists already, and fixtures are never written anew\n", to); return 1; }
    light_init();
    beacon_game();
    CHECK(save_write(to, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    PROBE_END();
}

// And that of version 5, with nothing left at its default.
static int make_version5(const char *to) {
    if (exists(to)) { fprintf(stderr, "%s exists already, and fixtures are never written anew\n", to); return 1; }
    light_init();
    beacon_game();
    game.has_blade = true; game.specters_left = 17;
    caches.items[0].specters = 0; caches.items[1].specters = 5;
    CHECK(save_write(to, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    PROBE_END();
}

int main(int argc, char **argv) {
    if (argc > 2 && strcmp(argv[1], "make-version3") == 0) return make_version3(argv[2]);
    if (argc > 2 && strcmp(argv[1], "make-version4") == 0) return make_version4(argv[2]);
    if (argc > 2 && strcmp(argv[1], "make-version5") == 0) return make_version5(argv[2]);
    const char *tmp = getenv("TMPDIR");
    snprintf(dir, sizeof dir, "%s/cavedive_probe_save.XXXXXX", tmp ? tmp : "/tmp");
    if (!mkdtemp(dir)) { perror(dir); return 1; }
    snprintf(path, sizeof path, "%s/save.bin", dir);
    snprintf(tmp_path, sizeof tmp_path, "%s.tmp", path);

    light_init();
    test_edit_log();
    test_pinned();
    test_round_trip();
    test_beacon_in_hand();
    test_old_save();
    test_version3_fixture();
    test_version4_fixture();
    test_version5_fixture();
    test_format();
    test_exact_state();
    test_play_on();
    test_large_save();
    test_rules();
    test_ladder_rules();
    test_beacon_rules();
    test_write_failures();
    test_damage(argc > 1 && strcmp(argv[1], "full") == 0);

    remove(path);
    remove(tmp_path);
    CHECK(rmdir(dir) == 0);
    PROBE_END();
}
