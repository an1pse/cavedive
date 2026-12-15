#include "vixx.h"

#define BLOCK_HALF 0.5f
#define LAMP_HALF  0.15f
#define CACHE_HALF 0.25f

// Keeps interpolated UVs off the tile's edge, where rounding could pick a texel of the next tile.
#define UV_INSET (1.0f / 32 / ATLAS_SIZE)

// `right` and `up` are the texture's axes as seen from outside the cube, and right x up = normal.
static const struct { int normal[3], right[3], up[3]; } cube_faces[6] = {
    { { 0, 0, -1 }, { -1, 0,  0 }, { 0, 1,  0 } },
    { { 0, 0,  1 }, {  1, 0,  0 }, { 0, 1,  0 } },
    { { -1, 0, 0 }, {  0, 0,  1 }, { 0, 1,  0 } },
    { {  1, 0, 0 }, {  0, 0, -1 }, { 0, 1,  0 } },
    { { 0, -1, 0 }, {  1, 0,  0 }, { 0, 0,  1 } },
    { { 0,  1, 0 }, {  1, 0,  0 }, { 0, 0, -1 } },
};

// Two counter-clockwise triangles, as positions along (right, up).
static const int face_corners[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };

// The machine's screen and keys are only on its front, +Z; their other faces are plain chassis.
static int face_tile(block_type b, int face) {
    bool front = cube_faces[face].normal[2] > 0;
    if ((b == MACHINE_SCREEN || b == MACHINE_KEYS) && !front) b = MACHINE_BODY;
    return b - 1;
}

// Appends one face of a cube centred on chunk-local (x, y, z).
static void emit_face(vx_chunk *chunk, int x, int y, int z, int face, float half, vec2s tile) {
    const int *n = cube_faces[face].normal, *r = cube_faces[face].right, *u = cube_faces[face].up;
    const float span = ATLAS_TILE_SIZE - 2 * UV_INSET;

    for (int i = 0; i < 6; ++i) {
        int s = face_corners[i][0], t = face_corners[i][1];
        float vertex[VERTEX_FLOATS] = {
            x + half * (n[0] + s * r[0] + t * u[0]),
            y + half * (n[1] + s * r[1] + t * u[1]),
            z + half * (n[2] + s * r[2] + t * u[2]),
            n[0], n[1], n[2],
            tile.x + UV_INSET + span * (1 + s) / 2,
            tile.y + UV_INSET + span * (1 - t) / 2,
        };
        da_append_many(&chunk->mesh, vertex, VERTEX_FLOATS);
    }
}

extern void chunk_mesh(vx_chunk *chunk) {
    int ox = (int)chunk->chunk_pos.x;
    int oy = (int)chunk->chunk_pos.y;
    int oz = (int)chunk->chunk_pos.z;

    for (int z = 0; z < CHUNK_SIZE; ++z) {
        for (int y = 0; y < CHUNK_SIZE; ++y) {
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                block_type b = chunk->blocks[BLOCK_INDEX(x, y, z)];
                if (b == AIR) continue;

                // Lamps and caches are small cubes: no neighbour ever hides a face.
                bool full = block_solid(b);
                float half = full ? BLOCK_HALF : b == LAMP ? LAMP_HALF : CACHE_HALF;
                for (int f = 0; f < 6; ++f) {
                    const int *n = cube_faces[f].normal;
                    if (full && world_solid_at(ox + x + n[0], oy + y + n[1], oz + z + n[2])) continue;
                    emit_face(chunk, x, y, z, f, half, atlas_tile_origin(face_tile(b, f)));
                }
            }
        }
    }
}
