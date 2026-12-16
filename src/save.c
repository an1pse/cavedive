#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "vixx.h"

// The file, little-endian: magic, u32 version, u32 seed, the fields of game_state in order (i32, enums too; f32; u8 for bool),
// feet (3 f32), yaw, pitch, u32 count and the edits (i32 index, u8 type), u32 count and the caches (i32 x, y, z, units).
// Edits are in ascending order of index, one per cell. Caches follow the order of their CACHE blocks' edits.
// Any change to this needs a new VERSION.
#define MAGIC "CDSV"
#define VERSION 2
#define FIXED_BYTES 78 // everything before the first edit, their count included
#define COUNT_BYTES 4
#define EDIT_BYTES 5
#define CACHE_BYTES 16

_Static_assert(sizeof(game_state) == 48, "game_state changed: save and load the new field, and raise VERSION and FIXED_BYTES");

// Bytes being written, in scratch memory. It has room for all of them from the start.
typedef struct {
    uint8_t *items;
    size_t count;
} byte_list;

// A parsed file. `edits` and `caches` point at the raw entries.
typedef struct {
    uint32_t seed;
    game_state game;
    vec3s feet;
    float yaw, pitch;
    const uint8_t *edits, *caches;
    uint32_t n_edits, n_caches;
} save_data;

// --- Writing

static void put_u8(byte_list *out, uint8_t v) { out->items[out->count++] = v; }
static void put_u32(byte_list *out, uint32_t v) { for (int i = 0; i < 4; ++i) put_u8(out, (uint8_t)(v >> 8 * i)); }
static void put_i32(byte_list *out, int32_t v) { put_u32(out, (uint32_t)v); }

static void put_f32(byte_list *out, float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    put_u32(out, bits);
}

static int compare_indexes(const void *a, const void *b) {
    int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
    return (x > y) - (x < y);
}

static void index_to_cell(int32_t index, int cell[3]) {
    cell[0] = index % WORLD_BLOCKS;
    cell[1] = index / WORLD_BLOCKS % CHUNK_SIZE;
    cell[2] = index / (WORLD_BLOCKS * CHUNK_SIZE);
}

// The world already holds the last write to each cell, so the log only has to say which cells changed.
// That makes at most one entry per logged edit, and one cache entry per cache.
static void put_edits(byte_list *out, byte_list *cache_blocks) {
    arena_mark mark = scratch_begin();
    int32_t *cells = arena_alloc(&scratch, world_edits.count, sizeof *cells);
    for (size_t i = 0; i < world_edits.count; ++i) cells[i] = world_edits.items[i].index;
    qsort(cells, world_edits.count, sizeof *cells, compare_indexes);
    size_t n = 0;
    for (size_t i = 0; i < world_edits.count; ++i)
        if (!n || cells[i] != cells[n - 1]) cells[n++] = cells[i];

    put_u32(out, (uint32_t)n);
    for (size_t i = 0; i < n; ++i) {
        int c[3];
        index_to_cell(cells[i], c);
        block_type b = world_get_block(c[0], c[1], c[2]);
        put_i32(out, cells[i]);
        put_u8(out, b);
        for (size_t k = 0; b == CACHE && k < caches.count; ++k) {
            const mineral_cache *m = &caches.items[k];
            if (memcmp(m->pos, c, sizeof c) != 0) continue;
            for (int a = 0; a < 3; ++a) put_i32(cache_blocks, c[a]);
            put_i32(cache_blocks, m->units);
        }
    }
    scratch_end(mark);
}

static void put_game(byte_list *out, const game_state *g) {
    put_i32(out, g->credits);
    put_i32(out, g->stake);
    put_i32(out, g->tool_tier);
    put_u8(out, g->has_lantern);
    put_i32(out, g->pack_tier);
    put_i32(out, g->lamps);
    put_i32(out, g->held);
    put_i32(out, g->carried);
    put_f32(out, g->fuel);
    put_f32(out, g->dark);
    put_u8(out, g->machine_owned);
    put_f32(out, g->game_time);
}

static void put_save(byte_list *out, vec3s feet, float yaw, float pitch) {
    for (int i = 0; i < 4; ++i) put_u8(out, MAGIC[i]);
    put_u32(out, VERSION);
    put_u32(out, wrld.seed);
    put_game(out, &game);
    for (int i = 0; i < 3; ++i) put_f32(out, feet.raw[i]);
    put_f32(out, yaw);
    put_f32(out, pitch);

    arena_mark mark = scratch_begin();
    byte_list cache_entries = { .items = arena_alloc(&scratch, caches.count, CACHE_BYTES) };
    put_edits(out, &cache_entries);
    put_u32(out, (uint32_t)caches.count);
    for (size_t i = 0; i < cache_entries.count; ++i) put_u8(out, cache_entries.items[i]);
    scratch_end(mark);
}

// --- Reading

typedef struct {
    const uint8_t *at;
    size_t left;
    bool ok; // turns false when the file is too short
} reader;

static const uint8_t *take(reader *r, size_t n) {
    if (n > r->left) {
        static const uint8_t zeros[4];
        r->ok = false;
        r->left = 0;
        return zeros;
    }
    const uint8_t *p = r->at;
    r->at += n;
    r->left -= n;
    return p;
}

static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int32_t get_i32(const uint8_t *p) { return (int32_t)get_u32(p); }

static uint32_t take_u32(reader *r) { return get_u32(take(r, 4)); }
static int32_t take_i32(reader *r) { return (int32_t)take_u32(r); }

static float take_f32(reader *r) {
    uint32_t bits = take_u32(r);
    float v;
    memcpy(&v, &bits, sizeof v);
    return v;
}

static bool take_game(reader *r, game_state *g) {
    g->credits   = take_i32(r);
    g->stake     = take_i32(r);
    g->tool_tier = take_i32(r);
    uint8_t lantern = *take(r, 1);
    g->has_lantern = lantern;
    g->pack_tier = take_i32(r);
    g->lamps     = take_i32(r);
    g->held      = (held_item)take_i32(r);
    g->carried   = take_i32(r);
    g->fuel      = take_f32(r);
    g->dark      = take_f32(r);
    uint8_t owned = *take(r, 1);
    g->machine_owned = owned;
    g->game_time = take_f32(r);
    return lantern <= 1 && owned <= 1 && game_valid(g);
}

// A count, then that many entries. Dividing keeps a huge count from overflowing.
static const uint8_t *take_entries(reader *r, size_t entry_bytes, uint32_t *count) {
    *count = take_u32(r);
    if (*count > r->left / entry_bytes) {
        r->ok = false;
        return NULL;
    }
    return take(r, *count * entry_bytes);
}

// The block that contains the position is inside the world. NaN fails.
static bool in_world(vec3s p) {
    return p.x >= -0.5f && p.x < WORLD_BLOCKS - 0.5f
        && p.y >= -0.5f && p.y < CHUNK_SIZE - 0.5f
        && p.z >= -0.5f && p.z < WORLD_BLOCKS - 0.5f;
}

// Blocks that only generation makes. An edit neither creates nor replaces one.
static bool is_pinned_block(uint8_t b) { return b == BOUNDARY || block_is_machine(b); }

static bool edits_and_caches_valid(const save_data *s) {
    int32_t last = -1;
    uint32_t n_caches = 0;
    for (uint32_t i = 0; i < s->n_edits; ++i) {
        const uint8_t *e = s->edits + (size_t)i * EDIT_BYTES;
        int32_t index = get_i32(e);
        uint8_t type = e[4];
        if (index <= last || index >= WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS) return false;
        last = index;

        int cell[3];
        index_to_cell(index, cell);
        if (type >= BLOCK_COUNT || is_pinned_block(type) || gen_pinned(cell[0], cell[1], cell[2])) return false;
        if (type != CACHE) continue;

        // Generation makes no CACHE blocks, so the entries must match these edits one to one.
        if (n_caches == s->n_caches) return false;
        const uint8_t *c = s->caches + (size_t)n_caches++ * CACHE_BYTES;
        for (int a = 0; a < 3; ++a)
            if (get_i32(c + 4 * a) != cell[a]) return false;
        if (get_i32(c + 12) <= 0) return false;
    }
    return n_caches == s->n_caches;
}

static bool parse(const uint8_t *bytes, size_t size, save_data *s) {
    reader r = { .at = bytes, .left = size, .ok = true };
    if (memcmp(take(&r, 4), MAGIC, 4) != 0 || take_u32(&r) != VERSION) return false;
    s->seed = take_u32(&r);
    if (!take_game(&r, &s->game)) return false;
    for (int i = 0; i < 3; ++i) s->feet.raw[i] = take_f32(&r);
    s->yaw   = take_f32(&r);
    s->pitch = take_f32(&r);
    if (!in_world(s->feet) || !isfinite(s->yaw) || !isfinite(s->pitch)) return false;
    s->edits  = take_entries(&r, EDIT_BYTES, &s->n_edits);
    s->caches = take_entries(&r, CACHE_BYTES, &s->n_caches);
    return r.ok && r.left == 0 && edits_and_caches_valid(s);
}

// The whole file in scratch memory, or NULL. The caller takes a mark before and ends it when done with the bytes.
static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *bytes = NULL;
    long end = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    // A folder can be opened too, and then claims an enormous size.
    const long most = 1024 + (long)WORLD_BLOCKS * CHUNK_SIZE * WORLD_BLOCKS * (EDIT_BYTES + CACHE_BYTES);
    if (end > 0 && end <= most && fseek(f, 0, SEEK_SET) == 0) {
        *size = (size_t)end;
        bytes = arena_alloc(&scratch, *size, 1);
        if (fread(bytes, 1, *size, f) != *size) bytes = NULL;
    }
    fclose(f);
    return bytes;
}

static void apply(const save_data *s) {
    world_generate(s->seed);
    for (uint32_t i = 0; i < s->n_edits; ++i) {
        const uint8_t *e = s->edits + (size_t)i * EDIT_BYTES;
        world_edit edit = { .index = get_i32(e), .type = e[4] };
        int c[3];
        index_to_cell(edit.index, c);
        world_write_block(c[0], c[1], c[2], edit.type);
        nob_da_append(&world_edits, edit);
    }
    caches.count = 0;
    for (uint32_t i = 0; i < s->n_caches; ++i) {
        const uint8_t *c = s->caches + (size_t)i * CACHE_BYTES;
        mineral_cache m = { .pos = { get_i32(c), get_i32(c + 4), get_i32(c + 8) }, .units = get_i32(c + 12) };
        nob_da_append(&caches, m);
    }
    game = s->game;
    light_rebuild_all();
}

extern bool save_valid(const char *path) {
    arena_mark mark = scratch_begin();
    size_t size;
    uint8_t *bytes = read_file(path, &size);
    save_data s;
    bool ok = bytes && parse(bytes, size, &s);
    scratch_end(mark);
    return ok;
}

extern bool save_read(const char *path, vec3s *feet, float *yaw, float *pitch) {
    arena_mark mark = scratch_begin();
    size_t size;
    uint8_t *bytes = read_file(path, &size);
    save_data s;
    bool ok = bytes && parse(bytes, size, &s);
    if (ok) {
        apply(&s);
        *feet  = s.feet;
        *yaw   = s.yaw;
        *pitch = s.pitch;
    }
    scratch_end(mark);
    return ok;
}

// --- Replacing the file

// Until the data is on the disk, a power cut after the rename could leave an empty file.
static bool flush_to_disk(FILE *f) {
    if (fflush(f) != 0) return false;
#ifndef _WIN32
    if (fsync(fileno(f)) != 0) return false;
#endif
    return true;
}

static bool write_file(const char *path, const byte_list *bytes) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        return false;
    }
    bool ok = fwrite(bytes->items, 1, bytes->count, f) == bytes->count && flush_to_disk(f);
    if (!ok) perror(path);
    if (fclose(f) != 0 && ok) {
        perror(path);
        ok = false;
    }
    if (!ok) remove(path);
    return ok;
}

// On Windows, rename() refuses to replace a file: a port needs MoveFileEx here.
static bool replace_file(const char *path, const byte_list *bytes) {
    size_t n = strlen(path) + sizeof ".tmp";
    arena_mark mark = scratch_begin();
    char *tmp = arena_alloc(&scratch, n, 1);
    snprintf(tmp, n, "%s.tmp", path);
    bool ok = write_file(tmp, bytes);
    if (ok && rename(tmp, path) != 0) {
        perror(path);
        remove(tmp);
        ok = false;
    }
    scratch_end(mark);
    return ok;
}

extern bool save_write(const char *path, vec3s feet, float yaw, float pitch) {
    arena_mark mark = scratch_begin();
    size_t most = FIXED_BYTES + world_edits.count * EDIT_BYTES + COUNT_BYTES + caches.count * CACHE_BYTES;
    byte_list bytes = { .items = arena_alloc(&scratch, most, 1) };
    put_save(&bytes, feet, yaw, pitch);
    // Never replace a good save with one that couldn't be loaded.
    save_data s;
    bool ok = parse(bytes.items, bytes.count, &s);
    if (ok) ok = replace_file(path, &bytes);
    else fprintf(stderr, "%s: the game's state isn't valid, so it wasn't saved\n", path);
    scratch_end(mark);
    return ok;
}
