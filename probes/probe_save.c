// Saving and loading. `probe_save full` also loads every damaged file that passes validation, which takes minutes.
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
    AT_FEET = 54, AT_YAW = 66, AT_PITCH = 70, AT_N_EDITS = 74, AT_EDITS = 78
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
        .held = HELD_LAMP, .carried = 13, .fuel = 33.5f, .dark = 0.75f, .game_time = 12.25f };
}

// --- Everything save_read may change, to tell whether it did.

typedef struct {
    uint64_t blocks, light, edits, caches;
    size_t n_edits, n_caches;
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
    snapshot s = { .n_edits = world_edits.count, .n_caches = caches.count, .seed = wrld.seed, .game = game };
    for (size_t i = 0; i < world_edits.count; ++i) {
        s.edits = hash(s.edits, &world_edits.items[i].index, sizeof(int32_t));
        s.edits = hash(s.edits, &world_edits.items[i].type, 1);
    }
    for (size_t i = 0; i < caches.count; ++i) s.caches = hash(s.caches, &caches.items[i], sizeof caches.items[i]);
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
        && a->carried == b->carried && a->machine_owned == b->machine_owned
        && float_bits(a->fuel) == float_bits(b->fuel) && float_bits(a->dark) == float_bits(b->dark)
        && float_bits(a->game_time) == float_bits(b->game_time);
}

static bool same(const snapshot *a, const snapshot *b) {
    return a->blocks == b->blocks && a->light == b->light && a->edits == b->edits && a->caches == b->caches
        && a->n_edits == b->n_edits && a->n_caches == b->n_caches && a->seed == b->seed && same_game(&a->game, &b->game);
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
    bool ok = g->credits >= 0 && g->stake >= 0 && g->stake <= 100 && g->lamps >= 0
        && g->tool_tier >= 0 && g->tool_tier < 3 && (g->held == HELD_TOOL || (g->held == HELD_LAMP && g->lamps > 0))
        && g->pack_tier >= 0 && g->pack_tier < 4;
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
    ok &= cache_blocks == caches.count;
    for (size_t i = 0; i < caches.count; ++i) {
        const mineral_cache *c = &caches.items[i];
        ok &= c->units > 0 && world_get_block(c->pos[0], c->pos[1], c->pos[2]) == CACHE;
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
    game.credits = 321; game.stake = 7; game.tool_tier = 1; game.lamps = 2; game.has_lantern = true; game.fuel = 120; game.held = HELD_LAMP; game.machine_owned = false;
    CHECK(save_write(path, (vec3s){256, 44.501f, 259}, -90, 5));
    CHECK(!exists(tmp_path));

    world_generate(WORLD_SEED); game_new(&game); caches.count = 0;
    game.held = HELD_TOOL; // so that a loaded `held` can't be a leftover
    ladder_record leftover = { .start = { 100, 30, 101 }, .type = LADDER_NX, .length = 2 };
    nob_da_append(&placed_ladders, leftover);
    vec3s feet; float yaw, pitch;
    CHECK(save_read(path, &feet, &yaw, &pitch));
    CHECK_INT((int)placed_ladders.count, 0); // the other world's ladders are gone
    CHECK(world_get_block(256, 46, 256) == LAMP); CHECK(world_get_block(100, 30, 100) == STONE);
    CHECK_INT(game.credits, 321); CHECK_INT(game.stake, 7); CHECK_INT(game.tool_tier, 1); CHECK_INT(game.lamps, 2);
    CHECK(game.has_lantern); CHECK_NEAR(game.fuel, 120, 1e-6); CHECK_INT(game.held, HELD_LAMP);
    CHECK_NEAR(feet.x, 256, 1e-6); CHECK_NEAR(feet.y, 44.501f, 1e-6);
    CHECK_NEAR(feet.z, 259, 1e-6); CHECK_NEAR(yaw, -90, 1e-6); CHECK_NEAR(pitch, 5, 1e-6);
    CHECK_INT((int)caches.count, 1); CHECK_INT(caches.items[0].units, 4);
    CHECK_INT(light_get(LIGHT_FIXED, 256, 46, 256), 14);

    game.credits = 999;
    file_image good = read_image(path), bad;
    write_image(path, good.bytes, good.size / 2); CHECK(refused());
    bad = good; bad.bytes[0] ^= 1; write_image(path, bad.bytes, bad.size); CHECK(refused());
    bad = good; bad.bytes[AT_VERSION] = 1; write_image(path, bad.bytes, bad.size);
    CHECK(!save_valid(path)); CHECK(refused()); // a version-1 save, otherwise whole
    write_image(path, NULL, 0); CHECK(refused());
    remove(path); CHECK(refused());
    CHECK_INT(game.credits, 999); CHECK(world_get_block(256, 46, 256) == LAMP);
    check_scratch_empty();
}

// A file that an earlier build wrote. Never write it again: if this fails, players' saves are broken.
static void test_old_save(void) {
    vec3s feet; float yaw, pitch;
    CHECK(save_read(FIXTURES "/version2.bin", &feet, &yaw, &pitch));
    CHECK_INT(game.credits, 321);
    CHECK_INT(world_edits.count, 5);
    CHECK_INT(caches.count, 2);
    CHECK_INT(world_get_block(256, 46, 256), LAMP);
    CHECK(save_write(path, feet, yaw, pitch));
    file_image old = read_image(FIXTURES "/version2.bin"), new = read_image(path);
    CHECK_INT(old.size, 139);
    CHECK(old.size == new.size && memcmp(old.bytes, new.bytes, old.size) == 0);
}

// The bytes themselves, so that a change of format can't go unnoticed.
static void test_format(void) {
    small_game();
    CHECK(save_write(path, (vec3s){ 256, 44.501f, 259 }, -90, 5));
    file_image f = read_image(path);
    const uint8_t *b = f.bytes;
    CHECK(memcmp(b, "CDSV\2\0\0\0", 8) == 0); CHECK_INT(get32(b + AT_SEED), WORLD_SEED);
    CHECK_INT(get32(b + AT_CREDITS), 321); CHECK_INT(get32(b + AT_STAKE), 7); CHECK_INT(get32(b + AT_TOOL), 1);
    CHECK_INT(b[AT_LANTERN], 1); CHECK_INT(get32(b + AT_PACK), 1); CHECK_INT(get32(b + AT_LAMPS), 2);
    CHECK_INT(get32(b + AT_HELD), 1); // the lamp
    CHECK_INT(get32(b + AT_CARRIED), 13); CHECK_INT(get32(b + AT_FUEL), float_bits(33.5f));
    CHECK_INT(get32(b + AT_DARK), float_bits(0.75f)); CHECK_INT(b[AT_OWNED], 0);
    CHECK_INT(get32(b + AT_TIME), float_bits(12.25f)); CHECK_INT(get32(b + AT_FEET + 8), float_bits(259));
    CHECK_INT(get32(b + AT_YAW), float_bits(-90)); CHECK_INT(get32(b + AT_PITCH), float_bits(5));
    CHECK_INT(get32(b + AT_N_EDITS), 5); // one entry per cell, however often it changed
    for (int i = 0; i < 5; ++i) {
        int32_t n = (int32_t)get32(b + AT_EDITS + 5 * i);
        CHECK_INT(b[AT_EDITS + 5 * i + 4],
                world_get_block(n % WORLD_BLOCKS, n / WORLD_BLOCKS % CHUNK_SIZE, n / (WORLD_BLOCKS * CHUNK_SIZE)));
    }
    CHECK_INT(get32(b + AT_EDITS + 25), 2);
    CHECK_INT((int)f.size, AT_EDITS + 25 + 4 + 2 * 16);
}

// Loading gives back exactly the saved game, and saving that again gives the same file.
static void check_exact(vec3s feet, float yaw, float pitch) {
    snapshot saved = full_snapshot();
    CHECK(save_write(path, feet, yaw, pitch));
    file_image first = read_image(path);

    // The game goes on before the load, leaving leftovers of every kind.
    int at[3];
    change(300, 40, 300, AIR); cache_drop(300, 40, 300, 50, at); change(301, 40, 300, LAMP);
    game.credits = 5; game.stake = 100; game.machine_owned = true; game.dark = 0.1f;

    vec3s f; float y, p;
    CHECK(save_read(path, &f, &y, &p));
    CHECK(memcmp(&f, &feet, sizeof f) == 0); CHECK(y == yaw); CHECK(p == pitch);
    snapshot loaded = full_snapshot();
    CHECK(loaded.blocks == saved.blocks); CHECK(loaded.light == saved.light);
    CHECK(same_game(&loaded.game, &saved.game)); CHECK_INT((int)loaded.n_caches, (int)saved.n_caches);
    CHECK_INT(loaded.seed, saved.seed);
    CHECK(state_is_valid(f, y, p));

    CHECK(save_write(path, f, y, p));
    file_image second = read_image(path);
    CHECK(first.size == second.size && memcmp(first.bytes, second.bytes, first.size) == 0);
}

static void test_exact_state(void) {
    const vec3s feet = { 123.456f, 30.501f, 400.75f };
    small_game(); check_exact(feet, 725.5f, -88.9f);
    game.fuel = 0; game.dark = 0.31f; check_exact(feet, -1234.5f, 0); // in the dark, lamp out
    game.fuel = 0; game.dark = 1; check_exact(feet, 0, 0);
    game.credits = INT32_MAX; game.stake = 100; game.machine_owned = true; game.tool_tier = 2;
    game.pack_tier = 3; game.carried = 60; game.lamps = INT32_MAX; game.fuel = game_fuel_max(&game);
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
        { AT_HELD, -1u, 0 }, { AT_HELD, 2, 0 }, { AT_HELD, 0x101, 0 }, { AT_HELD, 0, 1 },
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
        { n_caches, 1, 0 }, { n_caches, 3, 0 }, { n_caches, -1u, 0 }, { n_caches, 0x10000002u, 0 }, // times 16 wraps to 32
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
        { lamp_edit + 4, AIR, 1 }, { lamp_edit + 4, AGATE_SOFT, 1 }, { lamp_edit + 4, AGATE_HARD, 1 }, { lamp_edit + 4, BLOCK_COUNT, 0 }, { lamp_edit + 4, 0xFF, 0 },
        { lamp_edit + 4, BOUNDARY, 0 }, { lamp_edit + 4, MACHINE_BODY, 0 }, { lamp_edit + 4, MACHINE_KEYS, 0 },
        { lamp_edit + 4, CACHE, 0 }, { last_edit + 4, AIR, 0 }, // a block without its entry, and the reverse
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
    f = good; memcpy(f.bytes + cache + 16, f.bytes + cache, 12);
    write_image(path, f.bytes, f.size); CHECK(refused());
    // Coordinates outside the world that add up to the right index.
    f = good; put32(f.bytes + cache, 258 + WORLD_BLOCKS); put32(f.bytes + cache + 4, 44);
    write_image(path, f.bytes, f.size); CHECK(refused());
    f = good; f.size += 1; // a trailing byte
    write_image(path, f.bytes, f.size); CHECK(refused());
}

// Damages a small valid save in every place: each must be refused without a trace, or load into a valid game.
static void test_damage(bool load_all) {
    small_game();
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
    small_game();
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
    for (int z = 100; z < 120; ++z) for (int x = 100; x < 200; ++x) world_set_block(x, 30, z, AIR);
    setrlimit(RLIMIT_FSIZE, &small);
    wrote = save_write(path, feet, -90, 5);
    setrlimit(RLIMIT_FSIZE, &old);
    CHECK(!wrote); CHECK_KEPT();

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
    caches.count = 0; CHECK(!save_write(path, feet, -90, 5)); CHECK_KEPT();

    // What an interrupted save leaves behind is ignored by loading and replaced by the next save.
    write_image(tmp_path, "CDSV\2", 5);
    CHECK(save_read(path, &f, &y, &p)); CHECK_INT(game.credits, 321);
    CHECK(exists(tmp_path));
    CHECK(save_write(path, feet, -90, 5)); CHECK_KEPT();
    check_scratch_empty();
}

int main(int argc, char **argv) {
    const char *tmp = getenv("TMPDIR");
    snprintf(dir, sizeof dir, "%s/cavedive_probe_save.XXXXXX", tmp ? tmp : "/tmp");
    if (!mkdtemp(dir)) { perror(dir); return 1; }
    snprintf(path, sizeof path, "%s/save.bin", dir);
    snprintf(tmp_path, sizeof tmp_path, "%s.tmp", path);

    light_init();
    test_edit_log();
    test_pinned();
    test_round_trip();
    test_old_save();
    test_format();
    test_exact_state();
    test_play_on();
    test_large_save();
    test_rules();
    test_write_failures();
    test_damage(argc > 1 && strcmp(argv[1], "full") == 0);

    remove(path);
    remove(tmp_path);
    CHECK(rmdir(dir) == 0);
    PROBE_END();
}
