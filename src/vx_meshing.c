#include <string.h>
#include "vixx.h"

#define ALL_FACES  0x3f

// Keeps interpolated UVs off the tile's edge, where rounding could pick a texel of the next tile.
#define TEXEL_INSET (1.0f / 32)
#define UV_INSET_U (TEXEL_INSET / ATLAS_W)
#define UV_INSET_V (TEXEL_INSET / ATLAS_H)

// Where a ladder's tile has its first rail, across the rails, and a place between two rungs, along them. In texels.
#define RAIL_TEXEL 2
#define GAP_TEXEL  3
#define STRIP_TEXELS 2 // the width of a rail, and of the gap
// From a ladder's side to the outer edge of its rail, in blocks, as the wide faces draw it.
#define RAIL_MARGIN ((RAIL_TEXEL - TEXEL_INSET) / (ATLAS_TILE_TEXELS - 2 * TEXEL_INSET))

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

// A beacon shows the tile of its colour, 22 + colour.
#define BEACON_TILE_BASE 22

// The part of the atlas that a face shows: from lo to hi, in texels from the tile's top left. The face is drawn `inset`
// blocks inside its box.
typedef struct { int tile, lo[2], hi[2]; float inset; } face_art;

static int axis_of(const int direction[3]) { return direction[0] ? 0 : direction[1] ? 1 : 2; }

// A ladder's wide faces show the whole tile, and its narrow ones a strip: along its sides a rail, and at its ends the
// gap between two rungs, where only the two rails are cut across. The tile leaves a margin beside the rails, and a side at
// the edge of the cell would float there, so it moves in to the rail.
static face_art ladder_art(block_type b, int face, const float size[3]) {
    const int right = axis_of(cube_faces[face].right), up = axis_of(cube_faces[face].up);
    const bool narrow_u = size[right] < 0.5f, narrow_v = size[up] < 0.5f;
    const bool is_end = axis_of(cube_faces[face].normal) == ladder_axis(b);
    const bool is_side = !is_end && (narrow_u || narrow_v);
    const int strip = is_side ? RAIL_TEXEL : GAP_TEXEL;

    // The rails run along u in BRIDGE_X's tile and along v in the others.
    const bool along_u = is_end ? narrow_u : right == ladder_axis(b);
    const block_type shown = along_u ? BRIDGE_X : b == BRIDGE_X ? BRIDGE_Z : b;

    face_art art = { .tile = shown - 1, .hi = { ATLAS_TILE_TEXELS, ATLAS_TILE_TEXELS }, .inset = is_side ? RAIL_MARGIN : 0 };
    if (narrow_u) { art.lo[0] = strip; art.hi[0] = strip + STRIP_TEXELS; }
    if (narrow_v) { art.lo[1] = strip; art.hi[1] = strip + STRIP_TEXELS; }
    return art;
}

// The vertices of one face of a block at chunk-local (0, 0, 0).
typedef float face_vertices[6][VERTEX_FLOATS];

// `shown_tile` is what the face shows: face_tile, except on a beacon, whose colour decides it.
static void make_face(block_type b, int face, int shown_tile, face_vertices out) {
    const int *n = cube_faces[face].normal, *r = cube_faces[face].right, *u = cube_faces[face].up;
    float lo[3], hi[3], size[3];
    block_box(b, lo, hi);
    for (int a = 0; a < 3; ++a) size[a] = hi[a] - lo[a];

    face_art art = { .tile = shown_tile, .hi = { ATLAS_TILE_TEXELS, ATLAS_TILE_TEXELS } };
    if (block_is_ladder(b)) art = ladder_art(b, face, size);
    lo[axis_of(n)] += art.inset;
    hi[axis_of(n)] -= art.inset;
    const vec2s tile = atlas_tile_origin(art.tile);
    const float u0 = tile.x + (float)art.lo[0] / ATLAS_W + UV_INSET_U, u1 = tile.x + (float)art.hi[0] / ATLAS_W - UV_INSET_U;
    const float v0 = tile.y + (float)art.lo[1] / ATLAS_H + UV_INSET_V, v1 = tile.y + (float)art.hi[1] / ATLAS_H - UV_INSET_V;

    for (int i = 0; i < 6; ++i) {
        int s = face_corners[i][0], t = face_corners[i][1];
        for (int a = 0; a < 3; ++a) {
            out[i][a] = n[a] + s * r[a] + t * u[a] > 0 ? hi[a] : lo[a];
            out[i][3 + a] = n[a];
        }
        out[i][6] = s > 0 ? u1 : u0;
        out[i][7] = t > 0 ? v0 : v1;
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
        // Lamps, caches and ladders don't fill their cells, so rock beside them hides nothing. hide_joints handles ladders end to end.
        uint8_t not_full = row[x] == AIR ? 0 : ALL_FACES;
        shown[x] = block_solid(row[x]) ? shown[x] : not_full;
    }
}

// The faces that a ladder cell at world (x, y, z) shows: all but the ends that meet another cell of its type. Left in, those
// would show as stubs of rail inside the ladder.
static uint8_t hide_joints(block_type b, int x, int y, int z) {
    uint8_t shown = ALL_FACES;
    for (int f = 0; f < 6; ++f) {
        const int *n = cube_faces[f].normal;
        if (n[ladder_axis(b)] && world_get_block(x + n[0], y + n[1], z + n[2]) == b) shown &= ~(1 << f);
    }
    return shown;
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
        for (int f = 0; f < 6; ++f) make_face(b, f, face_tile(b, f), faces[b][f]);
    face_vertices beacon_faces[BEACON_MAX][6];
    for (int c = 0; c < BEACON_MAX; ++c)
        for (int f = 0; f < 6; ++f) make_face(BEACON, f, BEACON_TILE_BASE + c, beacon_faces[c][f]);

    for (int z = 0; z < CHUNK_SIZE; ++z) {
        for (int y = 0; y < CHUNK_SIZE; ++y) {
            uint8_t shown[CHUNK_SIZE];
            find_shown_faces(chunk, y, (int)chunk->chunk_pos.z + z, shown);
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                if (!shown[x]) continue;
                block_type b = chunk->blocks[BLOCK_INDEX(x, y, z)];
                if (block_is_ladder(b)) shown[x] = hide_joints(b, (int)chunk->chunk_pos.x + x, y, (int)chunk->chunk_pos.z + z);
                // With no entry in the list, which a valid state never has, a beacon takes the first colour.
                const int colour = b == BEACON ? beacon_colour_at((int)chunk->chunk_pos.x + x, y, (int)chunk->chunk_pos.z + z) : 0;
                for (int f = 0; f < 6; ++f) {
                    if (!(shown[x] >> f & 1)) continue;
                    emit_face(&chunk->mesh, b == BEACON ? beacon_faces[colour < 0 ? 0 : colour][f] : faces[b][f], x, y, z);
                }
            }
        }
    }
}
