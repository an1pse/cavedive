#include "vixx.h"

#define VOXEL_SCALE 0.5
// Six faces (-Z, +Z, -X, +X, -Y, +Y), two CCW triangles each: position (3) + normal (3).
static const float cube_faces[6][6][6] = {
    -VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  0.0f, -1.0f,
     VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  0.0f, -1.0f,
     VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  0.0f, -1.0f,
     VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  0.0f, -1.0f,
    -VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  0.0f, -1.0f,
    -VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  0.0f, -1.0f,

    -VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  0.0f,  1.0f,
     VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  0.0f,  1.0f,
     VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  0.0f,  1.0f,
     VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  0.0f,  1.0f,
    -VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  0.0f,  1.0f,
    -VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  0.0f,  1.0f,

    -VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE, -1.0f,  0.0f,  0.0f,
    -VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE, -1.0f,  0.0f,  0.0f,
    -VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE, -1.0f,  0.0f,  0.0f,
    -VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE, -1.0f,  0.0f,  0.0f,
    -VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE, -1.0f,  0.0f,  0.0f,
    -VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE, -1.0f,  0.0f,  0.0f,

     VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  1.0f,  0.0f,  0.0f,
     VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  1.0f,  0.0f,  0.0f,
     VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  1.0f,  0.0f,  0.0f,
     VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  1.0f,  0.0f,  0.0f,
     VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  1.0f,  0.0f,  0.0f,
     VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  1.0f,  0.0f,  0.0f,

    -VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  0.0f, -1.0f,  0.0f,
     VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  0.0f, -1.0f,  0.0f,
     VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  0.0f, -1.0f,  0.0f,
     VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  0.0f, -1.0f,  0.0f,
    -VOXEL_SCALE, -VOXEL_SCALE,  VOXEL_SCALE,  0.0f, -1.0f,  0.0f,
    -VOXEL_SCALE, -VOXEL_SCALE, -VOXEL_SCALE,  0.0f, -1.0f,  0.0f,

    -VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  1.0f,  0.0f,
    -VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  1.0f,  0.0f,
     VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  1.0f,  0.0f,
     VOXEL_SCALE,  VOXEL_SCALE,  VOXEL_SCALE,  0.0f,  1.0f,  0.0f,
     VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  1.0f,  0.0f,
    -VOXEL_SCALE,  VOXEL_SCALE, -VOXEL_SCALE,  0.0f,  1.0f,  0.0f
};

extern void chunk_mesh(vx_chunk *chunk) {
    int ox = (int)chunk->chunk_pos.x;
    int oy = (int)chunk->chunk_pos.y;
    int oz = (int)chunk->chunk_pos.z;

    for (int z = 0; z < CHUNK_SIZE; ++z) {
        for (int y = 0; y < CHUNK_SIZE; ++y) {
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                if (!block_solid(chunk->blocks[BLOCK_INDEX(x, y, z)])) continue;

                for (int f = 0; f < 6; ++f) {
                    const float *n = &cube_faces[f][0][3];
                    if (block_solid(world_get_block(ox + x + (int)n[0], oy + y + (int)n[1], oz + z + (int)n[2])))
                        continue;

                    for (int v = 0; v < 6; ++v) {
                        const float *p = cube_faces[f][v];
                        float vertex[VERTEX_FLOATS] = { p[0] + x, p[1] + y, p[2] + z, p[3], p[4], p[5] };
                        da_append_many(&chunk->mesh, vertex, VERTEX_FLOATS);
                    }
                }
            }
        }
    }
}
