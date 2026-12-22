#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif
#include "vixx.h"

// The file, little-endian: magic, u32 version, u32 seed, the fields of game_state in order (i32, enums too; f32; u8 for bool),
// except that has_blade is written before specters_left,
// feet (3 f32), yaw, pitch, u32 count and the edits (i32 index, u8 type), u32 count and the caches (i32 x, y, z, units,
// u8 specters),
// u32 count and the placed ladders (i32 x, y, z of the first cell, u8 type, u8 length),
// u32 count and the placed beacons (i32 x, y, z, u8 colour), in the order of placed_beacons.
// Edits are in ascending order of index, one per cell. Caches and ladders follow the order of the edits of their (first) cells.
// Any change to this needs a new VERSION. Version 2, which had no ladders, neither game_state.ladders nor the list, still loads,
// and so does version 3, which had no game_state.beacons and no beacons. Both load with no beacons. A beacon in hand, or a
// BEACON cell among the edits, is therefore refused in them: neither has any stock or list entry to go with it.
// Version 4 had no game_state.specters_left and has_blade, and no specters byte per cache. Versions 2 to 4 load with no
// blade, every wild specter left, and at each cache the number for the saved stake.
#define MAGIC "CDSV"
#define VERSION 5
#define OLDEST_VERSION 2
#define FIXED_BYTES 91 // everything before the first edit, their count included
#define COUNT_BYTES 4 // of the caches, of the ladders, and of the beacons
#define EDIT_BYTES 5
#define CACHE_BYTES 17
#define OLD_CACHE_BYTES 16 // before version 5
#define LADDER_BYTES 14
#define BEACON_BYTES 13

_Static_assert(sizeof(game_state) == 64, "game_state changed: save and load the new field, and raise VERSION and FIXED_BYTES");

// Bytes being written, in scratch memory. It has room for all of them from the start.
typedef struct {
    uint8_t *items;
    size_t count;
} byte_list;

// A parsed file. `edits`, `caches` and `ladders` point at the raw entries.
typedef struct {
    uint32_t seed;
    game_state game;
    size_t cache_bytes; // of one entry, by the file's version
    vec3s feet;
    float yaw, pitch;
    const uint8_t *edits, *caches, *ladders, *beacons;
    uint32_t n_edits, n_caches, n_ladders, n_beacons;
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
        cell_from_index(cells[i], c);
        block_type b = world_get_block(c[0], c[1], c[2]);
        put_i32(out, cells[i]);
        put_u8(out, b);
        const mineral_cache *m = b == CACHE ? cache_at(c) : NULL;
        if (!m) continue;
        for (int a = 0; a < 3; ++a) put_i32(cache_blocks, c[a]);
        put_i32(cache_blocks, m->units);
        put_u8(cache_blocks, (uint8_t)m->specters);
    }
    scratch_end(mark);
}

static int32_t first_cell(const ladder_record *r) { return LIGHT_INDEX(r->start[0], r->start[1], r->start[2]); }

static int compare_ladders(const void *a, const void *b) {
    int32_t x = first_cell(a), y = first_cell(b);
    return (x > y) - (x < y);
}

// Sorted, because the records' own order depends on what was dug, and saving a loaded game must give the same file.
static void put_ladders(byte_list *out) {
    arena_mark mark = scratch_begin();
    size_t n = placed_ladders.count;
    ladder_record *sorted = arena_alloc(&scratch, n, sizeof *sorted);
    for (size_t i = 0; i < n; ++i) sorted[i] = placed_ladders.items[i];
    qsort(sorted, n, sizeof *sorted, compare_ladders);
    put_u32(out, (uint32_t)n);
    for (size_t i = 0; i < n; ++i) {
        for (int a = 0; a < 3; ++a) put_i32(out, sorted[i].start[a]);
        put_u8(out, (uint8_t)sorted[i].type);
        put_u8(out, (uint8_t)sorted[i].length);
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
    put_i32(out, g->ladders);
    put_i32(out, g->beacons);
    put_u8(out, g->has_blade);
    put_i32(out, g->specters_left);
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
    put_ladders(out);
    put_u32(out, (uint32_t)placed_beacons.count);
    for (size_t i = 0; i < placed_beacons.count; ++i) {
        for (int a = 0; a < 3; ++a) put_i32(out, placed_beacons.items[i].pos[a]);
        put_u8(out, (uint8_t)placed_beacons.items[i].colour);
    }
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

static bool take_game(reader *r, uint32_t version, game_state *g) {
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
    g->ladders   = version >= 3 ? take_i32(r) : 0;
    g->beacons   = version >= 4 ? take_i32(r) : 0; // so that a beacon in hand fails game_valid in versions 2 and 3
    uint8_t blade = version >= 5 ? *take(r, 1) : 0;
    g->has_blade = blade;
    g->specters_left = version >= 5 ? take_i32(r) : SPECTERS_WILD;
    return lantern <= 1 && owned <= 1 && blade <= 1 && game_valid(g);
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
        cell_from_index(index, cell);
        if (type >= BLOCK_COUNT || is_pinned_block(type) || gen_pinned(cell[0], cell[1], cell[2])) return false;
        if (type != CACHE) continue;

        // Generation makes no CACHE blocks, so the entries must match these edits one to one.
        if (n_caches == s->n_caches) return false;
        const uint8_t *c = s->caches + (size_t)n_caches++ * s->cache_bytes;
        for (int a = 0; a < 3; ++a)
            if (get_i32(c + 4 * a) != cell[a]) return false;
        if (get_i32(c + 12) <= 0) return false;
        if (s->cache_bytes == CACHE_BYTES && c[16] > SPECTERS_PER_CACHE_MAX) return false;
    }
    return n_caches == s->n_caches;
}

static ladder_record get_ladder(const uint8_t *p) {
    return (ladder_record){ .start = { get_i32(p), get_i32(p + 4), get_i32(p + 8) }, .type = p[12], .length = p[13] };
}

// Its cells can be computed, and all are inside the world.
static bool ladder_fits(const ladder_record *r) {
    const int size[3] = { WORLD_BLOCKS, CHUNK_SIZE, WORLD_BLOCKS };
    if (!block_is_ladder(r->type) || r->length < 1 || r->length > LADDER_MAX) return false;
    for (int a = 0; a < 3; ++a)
        if (r->start[a] < 0 || r->start[a] >= size[a]) return false;
    int axis = ladder_axis(r->type);
    return r->start[axis] + r->length <= size[axis];
}

static int compare_to_edit(const void *index, const void *edit) {
    int32_t x = *(const int32_t *)index, y = get_i32(edit);
    return (x > y) - (x < y);
}

// Generation makes no ladder cells, so each one is an edit, and every such edit must be in exactly one record.
// A version 2 file has no records, so any ladder cell in it fails here. Needs valid edits, because it searches them.
static bool ladders_valid(const save_data *s) {
    arena_mark mark = scratch_begin();
    bool *covered = arena_alloc_zeroed(&scratch, s->n_edits, sizeof *covered), ok = true;
    int32_t last = -1;
    for (uint32_t i = 0; ok && i < s->n_ladders; ++i) {
        const ladder_record r = get_ladder(s->ladders + (size_t)i * LADDER_BYTES);
        ok = ladder_fits(&r) && first_cell(&r) > last;
        if (ok) last = first_cell(&r);
        for (int k = 0; ok && k < r.length; ++k) {
            int c[3];
            ladder_cell(&r, k, c);
            int32_t index = LIGHT_INDEX(c[0], c[1], c[2]);
            const uint8_t *e = bsearch(&index, s->edits, s->n_edits, EDIT_BYTES, compare_to_edit);
            size_t n = e ? (size_t)(e - s->edits) / EDIT_BYTES : 0;
            ok = e && e[4] == r.type && !covered[n];
            if (ok) covered[n] = true;
        }
    }
    for (uint32_t i = 0; ok && i < s->n_edits; ++i)
        ok = covered[i] || !block_is_ladder(s->edits[(size_t)i * EDIT_BYTES + 4]);
    scratch_end(mark);
    return ok;
}

// Generation makes no BEACON cells, so each one is an edit, and every such edit must have exactly one entry, with a colour
// the mesher's table has, used once. A version 2 or 3 file has no entries, so any BEACON cell in it fails here.
// Needs valid edits, because it searches them. Judging the data before anything is applied leaves the game untouched on refusal.
static bool beacons_valid(const save_data *s) {
    if (s->n_beacons > BEACON_MAX) return false;
    arena_mark mark = scratch_begin();
    bool *covered = arena_alloc_zeroed(&scratch, s->n_edits, sizeof *covered), ok = true;
    unsigned seen = 0;
    for (uint32_t i = 0; ok && i < s->n_beacons; ++i) {
        const uint8_t *b = s->beacons + (size_t)i * BEACON_BYTES;
        int32_t pos[3] = { get_i32(b), get_i32(b + 4), get_i32(b + 8) };
        ok = b[12] < BEACON_MAX && !(seen >> b[12] & 1);
        seen |= 1u << (b[12] & 31);
        for (int a = 0; ok && a < 3; ++a) ok = pos[a] >= 0 && pos[a] < (a == 1 ? CHUNK_SIZE : WORLD_BLOCKS);
        if (!ok) break;
        int32_t index = LIGHT_INDEX(pos[0], pos[1], pos[2]);
        const uint8_t *e = bsearch(&index, s->edits, s->n_edits, EDIT_BYTES, compare_to_edit);
        size_t n = e ? (size_t)(e - s->edits) / EDIT_BYTES : 0;
        ok = e && e[4] == BEACON && !covered[n];
        if (ok) covered[n] = true;
    }
    for (uint32_t i = 0; ok && i < s->n_edits; ++i)
        ok = covered[i] || s->edits[(size_t)i * EDIT_BYTES + 4] != BEACON;
    scratch_end(mark);
    return ok;
}

static bool parse(const uint8_t *bytes, size_t size, save_data *s) {
    reader r = { .at = bytes, .left = size, .ok = true };
    if (memcmp(take(&r, 4), MAGIC, 4) != 0) return false;
    const uint32_t version = take_u32(&r);
    if (version < OLDEST_VERSION || version > VERSION) return false;
    s->seed = take_u32(&r);
    if (!take_game(&r, version, &s->game)) return false;
    for (int i = 0; i < 3; ++i) s->feet.raw[i] = take_f32(&r);
    s->yaw   = take_f32(&r);
    s->pitch = take_f32(&r);
    if (!in_world(s->feet) || !isfinite(s->yaw) || !isfinite(s->pitch)) return false;
    s->edits  = take_entries(&r, EDIT_BYTES, &s->n_edits);
    s->cache_bytes = version >= 5 ? CACHE_BYTES : OLD_CACHE_BYTES;
    s->caches = take_entries(&r, s->cache_bytes, &s->n_caches);
    s->ladders = NULL;
    s->n_ladders = 0;
    if (version >= 3) s->ladders = take_entries(&r, LADDER_BYTES, &s->n_ladders);
    s->beacons = NULL;
    s->n_beacons = 0;
    if (version >= 4) s->beacons = take_entries(&r, BEACON_BYTES, &s->n_beacons);
    return r.ok && r.left == 0 && edits_and_caches_valid(s) && ladders_valid(s) && beacons_valid(s);
}

// The whole file in scratch memory, or NULL. The caller takes a mark before and ends it when done with the bytes.
static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *bytes = NULL;
    long end = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    // A folder can be opened too, and then claims an enormous size. A cell holds a cache, part of a ladder or a beacon, never
    // more than one, and a cache takes the most bytes.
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
        cell_from_index(edit.index, c);
        world_write_block(c[0], c[1], c[2], edit.type);
        da_append(&world_edits, edit);
    }
    caches.count = 0;
    for (uint32_t i = 0; i < s->n_caches; ++i) {
        const uint8_t *c = s->caches + (size_t)i * s->cache_bytes;
        mineral_cache m = { .pos = { get_i32(c), get_i32(c + 4), get_i32(c + 8) }, .units = get_i32(c + 12),
                            .specters = s->cache_bytes == CACHE_BYTES ? c[16] : stake_bonus(s->game.stake) };
        da_append(&caches, m);
    }
    // parse already matched these entries to the BEACON edits written above, and every colour is below BEACON_MAX.
    placed_beacons.count = 0;
    for (uint32_t i = 0; i < s->n_beacons; ++i) {
        const uint8_t *b = s->beacons + (size_t)i * BEACON_BYTES;
        placed_beacon p = { .pos = { get_i32(b), get_i32(b + 4), get_i32(b + 8) }, .colour = b[12] };
        da_append(&placed_beacons, p);
    }
    placed_ladders.count = 0;
    for (uint32_t i = 0; i < s->n_ladders; ++i) {
        const ladder_record r = get_ladder(s->ladders + (size_t)i * LADDER_BYTES);
        da_append(&placed_ladders, r);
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
#ifdef F_FULLFSYNC
    // On macOS, fsync may leave the data in the drive's own cache. Not every file system knows this call.
    if (fcntl(fileno(f), F_FULLFSYNC) == 0) return true;
#endif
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
    size_t most = FIXED_BYTES + world_edits.count * EDIT_BYTES + COUNT_BYTES + caches.count * CACHE_BYTES
                + COUNT_BYTES + placed_ladders.count * LADDER_BYTES + COUNT_BYTES + placed_beacons.count * BEACON_BYTES;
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
