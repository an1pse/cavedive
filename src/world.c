#include <math.h>
#include <string.h>
#include "vixx.h"

vx_world wrld = {0};
world_edit_list world_edits;

// Allocates the chunks on first use and sets their positions and bounding boxes.
extern void world_init_chunks(void) {
    if (!wrld.chunks) wrld.chunks = arena_alloc_zeroed(&permanent, GRID_AREA, sizeof(vx_chunk));

    for (int cz = 0; cz < WORLD_SIZE; ++cz) {
        for (int cx = 0; cx < WORLD_SIZE; ++cx) {
            vx_chunk *chunk = &wrld.chunks[cz * WORLD_SIZE + cx];
            chunk->chunk_pos = (vec3s){ cx * CHUNK_SIZE, 0.0f, cz * CHUNK_SIZE };
            // Blocks are unit cubes centred on integer coordinates.
            chunk->bounding_box.min = glms_vec3_subs(chunk->chunk_pos, 0.5f);
            chunk->bounding_box.max = glms_vec3_adds(chunk->chunk_pos, CHUNK_SIZE - 0.5f);
        }
    }
}

extern void world_fill(block_type b) {
    world_init_chunks();
    for (int i = 0; i < GRID_AREA; ++i)
        memset(wrld.chunks[i].blocks, b, sizeof wrld.chunks[i].blocks);
}

extern bool world_in_room(int x, int y, int z) {
    const int p[3] = { x, y, z };
    for (int i = 0; i < 3; ++i)
        if (p[i] < wrld.room_min[i] || p[i] > wrld.room_max[i]) return false;
    return wrld.has_machine;
}

extern bool block_is_machine(block_type b) {
    return b >= MACHINE_BODY && b <= MACHINE_KEYS;
}

static bool in_world(int x, int y, int z) {
    return x >= 0 && y >= 0 && z >= 0 && x < WORLD_BLOCKS && y < CHUNK_SIZE && z < WORLD_BLOCKS;
}

static vx_chunk *chunk_at(int x, int z) {
    return &wrld.chunks[(z / CHUNK_SIZE) * WORLD_SIZE + x / CHUNK_SIZE];
}

extern block_type world_get_block(int x, int y, int z) {
    if (!in_world(x, y, z)) return AIR;
    return chunk_at(x, z)->blocks[BLOCK_INDEX(x % CHUNK_SIZE, y, z % CHUNK_SIZE)];
}

extern bool world_solid_at(int x, int y, int z) {
    return !in_world(x, y, z) || block_solid(world_get_block(x, y, z));
}

extern bool world_blocks_player(int x, int y, int z) {
    return world_solid_at(x, y, z) || block_is_bridge(world_get_block(x, y, z));
}

extern bool world_free_at(int x, int y, int z) {
    return in_world(x, y, z) && world_get_block(x, y, z) == AIR;
}

// For generation and save loading only: never a player edit. Returns false outside the world.
extern bool world_write_block(int x, int y, int z, block_type block) {
    if (!in_world(x, y, z)) return false;
    chunk_at(x, z)->blocks[BLOCK_INDEX(x % CHUNK_SIZE, y, z % CHUNK_SIZE)] = block;
    return true;
}

// A player edit, logged for the save file.
extern bool world_set_block(int x, int y, int z, block_type block) {
    if (!world_write_block(x, y, z, block)) return false;
    world_edit edit = { .index = LIGHT_INDEX(x, y, z), .type = block };
    nob_da_append(&world_edits, edit);
    return true;
}

// The chunk holding block (x, z), plus each neighbour chunk that meshes a face against it.
extern size_t world_affected_chunks(int x, int z, vx_chunk *out[3]) {
    size_t n = 0;
    out[n++] = chunk_at(x, z);
    int lx = x % CHUNK_SIZE, lz = z % CHUNK_SIZE;
    if (lx == 0 && x > 0)                              out[n++] = chunk_at(x - 1, z);
    if (lx == CHUNK_SIZE - 1 && x + 1 < WORLD_BLOCKS)  out[n++] = chunk_at(x + 1, z);
    if (lz == 0 && z > 0)                              out[n++] = chunk_at(x, z - 1);
    if (lz == CHUNK_SIZE - 1 && z + 1 < WORLD_BLOCKS)  out[n++] = chunk_at(x, z + 1);
    return n;
}

// Whether the ray meets the box that the block in its cell is drawn as, at most max_dist away. `o` is relative to the
// cell's centre. The normal is the face it enters, or zero if it starts inside.
static bool ray_meets_box(const float o[3], const float d[3], block_type b, float max_dist, int normal[3]) {
    float lo[3], hi[3];
    block_box(b, lo, hi);
    float enter = -INFINITY, leave = INFINITY;
    int axis = 0;
    for (int i = 0; i < 3; ++i) {
        if (d[i] == 0.0f) {
            if (o[i] < lo[i] || o[i] > hi[i]) return false;
            continue;
        }
        float front = d[i] > 0.0f ? lo[i] : hi[i], back = d[i] > 0.0f ? hi[i] : lo[i];
        float t_in = (front - o[i]) / d[i], t_out = (back - o[i]) / d[i];
        if (t_in > enter) { enter = t_in; axis = i; }
        if (t_out < leave) leave = t_out;
    }
    if (enter > leave || leave < 0.0f || enter > max_dist) return false;
    for (int i = 0; i < 3; ++i) normal[i] = 0;
    if (enter >= 0.0f) normal[axis] = d[axis] > 0.0f ? -1 : 1;
    return true;
}

// Amanatides & Woo grid traversal. Blocks are centred on integer coordinates,
// so the ray is shifted by half a block to put cell boundaries on integers.
static voxel_hit raycast(vec3s origin, vec3s dir, float max_dist, bool solid_only) {
    voxel_hit result = {0};
    float o[3] = { origin.x + 0.5f, origin.y + 0.5f, origin.z + 0.5f };
    float d[3] = { dir.x, dir.y, dir.z };
    int cell[3], step[3];
    float t_max[3], t_delta[3];

    for (int i = 0; i < 3; ++i) {
        cell[i] = (int)floorf(o[i]);
        if (d[i] > 0.0f) {
            step[i] = 1;  t_delta[i] = 1.0f / d[i];  t_max[i] = (cell[i] + 1 - o[i]) * t_delta[i];
        } else if (d[i] < 0.0f) {
            step[i] = -1; t_delta[i] = -1.0f / d[i]; t_max[i] = (o[i] - cell[i]) * t_delta[i];
        } else {
            step[i] = 0;  t_delta[i] = INFINITY;     t_max[i] = INFINITY;
        }
    }

    float t = 0.0f;
    while (t <= max_dist) {
        block_type b = world_get_block(cell[0], cell[1], cell[2]);
        bool hit = block_solid(b);
        if (!hit && b != AIR && !solid_only) {
            const float from_centre[3] = { origin.x - cell[0], origin.y - cell[1], origin.z - cell[2] };
            hit = ray_meets_box(from_centre, d, b, max_dist, result.normal);
        }
        if (hit) {
            result.hit = true;
            for (int i = 0; i < 3; ++i) result.block[i] = cell[i];
            return result;
        }
        int axis = t_max[0] < t_max[1] ? (t_max[0] < t_max[2] ? 0 : 2) : (t_max[1] < t_max[2] ? 1 : 2);
        t = t_max[axis];
        cell[axis] += step[axis];
        t_max[axis] += t_delta[axis];
        for (int i = 0; i < 3; ++i) result.normal[i] = 0;
        result.normal[axis] = -step[axis];
    }
    return (voxel_hit){0};
}

extern voxel_hit world_raycast(vec3s origin, vec3s dir, float max_dist) {
    return raycast(origin, dir, max_dist, false);
}

extern voxel_hit world_raycast_solid(vec3s origin, vec3s dir, float max_dist) {
    return raycast(origin, dir, max_dist, true);
}
