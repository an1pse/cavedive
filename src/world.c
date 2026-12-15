#define STB_PERLIN_IMPLEMENTATION
#include "stb_perlin.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "vixx.h"

vx_world wrld = {0};

static void chunk_generate(vx_chunk *chunk) {
    const float scale = 0.1f;
    for (int z = 0; z < CHUNK_SIZE; ++z) {
        for (int y = 0; y < CHUNK_SIZE; ++y) {
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                float wx = chunk->chunk_pos.x + x;
                float wy = chunk->chunk_pos.y + y;
                float wz = chunk->chunk_pos.z + z;
                float noise = stb_perlin_fbm_noise3(wx * scale, wy * scale, wz * scale, 1.0f, 0.75f, 12);
                float unsigned_noise = (noise + 1.0f) * 0.5f;
                chunk->blocks[BLOCK_INDEX(x, y, z)] = unsigned_noise >= 0.55f ? STONE : AIR;
            }
        }
    }
}

// Allocates the chunks on first use and sets their positions and bounding boxes.
static void world_init_chunks(void) {
    if (!wrld.chunks) wrld.chunks = calloc(GRID_AREA, sizeof(vx_chunk));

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

extern void world_generate(void) {
    world_init_chunks();
    for (int i = 0; i < GRID_AREA; ++i) chunk_generate(&wrld.chunks[i]);
}

extern void world_fill(block_type b) {
    world_init_chunks();
    for (int i = 0; i < GRID_AREA; ++i)
        memset(wrld.chunks[i].blocks, b, sizeof wrld.chunks[i].blocks);
}

extern bool block_solid(block_type b) {
    return b != AIR && b != LAMP && b != CACHE;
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

static bool open_air(int x, int y, int z) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (block_solid(world_get_block(x + dx, y + dy, z + dz))) return false;
    return true;
}

// First block, walking outward from the world centre, with a 3x3x3 pocket of air around it.
extern vec3s world_spawn_point(void) {
    const int c = WORLD_BLOCKS / 2;
    for (int d = 0; d < c; ++d)
        for (int y = CHUNK_SIZE / 2; y < CHUNK_SIZE - 1; ++y)
            if (open_air(c + d, y, c)) return (vec3s){ c + d, y, c };
    return (vec3s){ c, CHUNK_SIZE / 2, c };
}


extern bool world_set_block(int x, int y, int z, block_type block) {
    if (!in_world(x, y, z)) return false;
    chunk_at(x, z)->blocks[BLOCK_INDEX(x % CHUNK_SIZE, y, z % CHUNK_SIZE)] = block;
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

// Amanatides & Woo grid traversal. Blocks are centred on integer coordinates,
// so the ray is shifted by half a block to put cell boundaries on integers.
extern voxel_hit world_raycast(vec3s origin, vec3s dir, float max_dist) {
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
        if (world_get_block(cell[0], cell[1], cell[2]) != AIR) {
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
