#define STB_PERLIN_IMPLEMENTATION
#include "stb_perlin.h"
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
                chunk->blocks[BLOCK_INDEX(x, y, z)] = unsigned_noise >= 0.55f ? SOLID : AIR;
            }
        }
    }
}

extern void world_generate(void) {
    wrld.chunks = calloc(GRID_AREA, sizeof(vx_chunk));

    for (int cz = 0; cz < WORLD_SIZE; ++cz) {
        for (int cx = 0; cx < WORLD_SIZE; ++cx) {
            vx_chunk *chunk = &wrld.chunks[cz * WORLD_SIZE + cx];
            chunk->chunk_pos = (vec3s){ cx * CHUNK_SIZE, 0.0f, cz * CHUNK_SIZE };
            // Blocks are unit cubes centred on integer coordinates.
            chunk->bounding_box.min = glms_vec3_subs(chunk->chunk_pos, 0.5f);
            chunk->bounding_box.max = glms_vec3_adds(chunk->chunk_pos, CHUNK_SIZE - 0.5f);
            chunk_generate(chunk);
        }
    }
}

static bool open_air(int x, int y, int z) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (world_get_block(x + dx, y + dy, z + dz) != AIR) return false;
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

extern block_type world_get_block(int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0 || x >= WORLD_BLOCKS || y >= CHUNK_SIZE || z >= WORLD_BLOCKS)
        return AIR;
    vx_chunk *chunk = &wrld.chunks[(z / CHUNK_SIZE) * WORLD_SIZE + x / CHUNK_SIZE];
    return chunk->blocks[BLOCK_INDEX(x % CHUNK_SIZE, y, z % CHUNK_SIZE)];
}
