#include <string.h>
#include "vixx.h"

#define BLOCK_HALF 0.5f
#define LAMP_HALF  0.15f
#define CACHE_HALF 0.25f
#define ALL_FACES  0x3f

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

// The vertices of one face of a block at chunk-local (0, 0, 0).
typedef float face_vertices[6][VERTEX_FLOATS];

static void make_face(block_type b, int face, face_vertices out) {
    const int *n = cube_faces[face].normal, *r = cube_faces[face].right, *u = cube_faces[face].up;
    const float half = b == LAMP ? LAMP_HALF : b == CACHE ? CACHE_HALF : BLOCK_HALF;
    const float span = ATLAS_TILE_SIZE - 2 * UV_INSET;
    const vec2s tile = atlas_tile_origin(face_tile(b, face));

    for (int i = 0; i < 6; ++i) {
        int s = face_corners[i][0], t = face_corners[i][1];
        for (int a = 0; a < 3; ++a) {
            out[i][a] = half * (n[a] + s * r[a] + t * u[a]);
            out[i][3 + a] = n[a];
        }
        out[i][6] = tile.x + UV_INSET + span * (1 + s) / 2;
        out[i][7] = tile.y + UV_INSET + span * (1 - t) / 2;
    }
}

// Appends a face, moved to chunk-local (x, y, z).
static void emit_face(vx_mesh *mesh, const face_vertices face, int x, int y, int z) {
    da_reserve(mesh, mesh->count + 6 * VERTEX_FLOATS);
    float *out = mesh->items + mesh->count;
    for (int i = 0; i < 6; ++i, out += VERTEX_FLOATS) {
        memcpy(out, face[i], sizeof face[i]);
        out[0] += x;
        out[1] += y;
        out[2] += z;
    }
    mesh->count += 6 * VERTEX_FLOATS;
}

// The chunk's row of blocks along x, at height y and world z. NULL outside the world.
static const block_type *block_row(const vx_chunk *chunk, int y, int z) {
    if (y < 0 || y >= CHUNK_SIZE || z < 0 || z >= WORLD_BLOCKS) return NULL;
    int cx = (int)chunk->chunk_pos.x / CHUNK_SIZE;
    return &wrld.chunks[z / CHUNK_SIZE * WORLD_SIZE + cx].blocks[BLOCK_INDEX(0, y, z % CHUNK_SIZE)];
}

// Sets bit `face` of shown[x] wherever the neighbour across that face isn't solid. Everything outside the world is.
static void mark_open(uint8_t *shown, const block_type *neighbours, int face) {
    if (!neighbours) return;
    const uint8_t bit = 1 << face;
    for (int x = 0; x < CHUNK_SIZE; ++x) shown[x] |= block_solid(neighbours[x]) ? 0 : bit;
}

// Sets bit f of shown[x] if block x of the row shows face f of cube_faces. Each pass is a plain byte loop, which the compiler vectorizes;
// one test per block and face would take several times as long.
static void find_shown_faces(const vx_chunk *chunk, int y, int z, uint8_t shown[CHUNK_SIZE]) {
    int ox = (int)chunk->chunk_pos.x;
    const block_type *row = block_row(chunk, y, z);
    block_type padded[CHUNK_SIZE + 2];
    padded[0] = world_solid_at(ox - 1, y, z) ? BOUNDARY : AIR;
    memcpy(padded + 1, row, CHUNK_SIZE);
    padded[CHUNK_SIZE + 1] = world_solid_at(ox + CHUNK_SIZE, y, z) ? BOUNDARY : AIR;

    memset(shown, 0, CHUNK_SIZE);
    mark_open(shown, block_row(chunk, y, z - 1), 0);
    mark_open(shown, block_row(chunk, y, z + 1), 1);
    mark_open(shown, padded, 2);
    mark_open(shown, padded + 2, 3);
    mark_open(shown, block_row(chunk, y - 1, z), 4);
    mark_open(shown, block_row(chunk, y + 1, z), 5);
    for (int x = 0; x < CHUNK_SIZE; ++x) {
        // Lamps and caches are small cubes: no neighbour ever hides a face.
        uint8_t not_full = row[x] == AIR ? 0 : ALL_FACES;
        shown[x] = block_solid(row[x]) ? shown[x] : not_full;
    }
}

// The last released buffer. A mesh is megabytes, and fresh memory of that size costs a page fault every 16 KB.
static vx_mesh spare;

extern void chunk_mesh_release(vx_chunk *chunk) {
    da_free(spare);
    spare = chunk->mesh;
    spare.count = 0;
    chunk->mesh = (vx_mesh){0};
}

extern void chunk_mesh(vx_chunk *chunk) {
    if (!chunk->mesh.items) {
        chunk->mesh = spare;
        spare = (vx_mesh){0};
    }

    face_vertices faces[BLOCK_COUNT][6];
    for (int b = AIR + 1; b < BLOCK_COUNT; ++b)
        for (int f = 0; f < 6; ++f) make_face(b, f, faces[b][f]);

    for (int z = 0; z < CHUNK_SIZE; ++z) {
        for (int y = 0; y < CHUNK_SIZE; ++y) {
            uint8_t shown[CHUNK_SIZE];
            find_shown_faces(chunk, y, (int)chunk->chunk_pos.z + z, shown);
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                if (!shown[x]) continue;
                block_type b = chunk->blocks[BLOCK_INDEX(x, y, z)];
                for (int f = 0; f < 6; ++f)
                    if (shown[x] >> f & 1) emit_face(&chunk->mesh, faces[b][f], x, y, z);
            }
        }
    }
}
