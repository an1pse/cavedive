#include "probe.h"

#define FACE_FLOATS (6 * VERTEX_FLOATS)

static size_t mesh_floats(vx_chunk *c) {
    c->mesh.count = 0;
    chunk_mesh(c);
    return c->mesh.count;
}

static size_t world_faces(void) {
    size_t floats = 0;
    for (int i = 0; i < GRID_AREA; ++i) floats += mesh_floats(&wrld.chunks[i]);
    return floats / FACE_FLOATS;
}

static float dot(const float a[3], const float b[3]) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

static void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1]*b[2] - a[2]*b[1];
    out[1] = a[2]*b[0] - a[0]*b[2];
    out[2] = a[0]*b[1] - a[1]*b[0];
}

// The block whose tile a face shows: the machine's screen and keys are only on its front (+Z).
static block_type shown_on(block_type b, const float n[3]) {
    if (b == MACHINE_SCREEN || b == MACHINE_KEYS) return n[2] == 1 ? b : MACHINE_BODY;
    return b;
}

// One quad of a cube centred on (5, 5, 5): size, winding, and the tile shown whole, upright and unmirrored.
static void check_face(const float *face, block_type b, float half) {
    const float *n = face + 3;
    const int tile = shown_on(b, n) - 1;
    const float u0 = (tile % 8) * ATLAS_TILE_U, v0 = (tile / 8) * ATLAS_TILE_V;
    float umin = 1, umax = 0, vmin = 1, vmax = 0;

    CHECK_NEAR(dot(n, n), 1, 1e-6);
    for (int i = 0; i < 6; ++i) {
        const float *p = face + i * VERTEX_FLOATS;
        const float d[3] = { p[0] - 5, p[1] - 5, p[2] - 5 };
        for (int a = 0; a < 3; ++a) { CHECK_NEAR(fabsf(d[a]), half, 1e-5); CHECK(p[3 + a] == n[a]); }
        CHECK_NEAR(dot(d, n), half, 1e-5);
        umin = fminf(umin, p[6]); umax = fmaxf(umax, p[6]);
        vmin = fminf(vmin, p[7]); vmax = fmaxf(vmax, p[7]);
        // v grows downward in the image, so the top of a side face has the smaller v.
        if (n[1] == 0) CHECK((d[1] > 0) == (p[7] < v0 + ATLAS_TILE_V / 2));
    }
    // Strictly inside the tile, so rounding can't reach a neighbour, yet less than 1/10 texel short of its edges.
    const float su = 0.1f / ATLAS_W, sv = 0.1f / ATLAS_H;
    CHECK(umin > u0); CHECK(umin < u0 + su); CHECK(umax < u0 + ATLAS_TILE_U); CHECK(umax > u0 + ATLAS_TILE_U - su);
    CHECK(vmin > v0); CHECK(vmin < v0 + sv); CHECK(vmax < v0 + ATLAS_TILE_V); CHECK(vmax > v0 + ATLAS_TILE_V - sv);

    for (int t = 0; t < 2; ++t) {
        const float *p0 = face + 3 * t * VERTEX_FLOATS, *p1 = p0 + VERTEX_FLOATS, *p2 = p1 + VERTEX_FLOATS;
        float e1[3], e2[3], facing[3];
        for (int a = 0; a < 3; ++a) { e1[a] = p1[a] - p0[a]; e2[a] = p2[a] - p0[a]; }
        cross(e1, e2, facing);
        CHECK(dot(facing, n) > 0); // counter-clockwise from outside
        // The image's y axis points down, so an unmirrored texture turns the other way in UV space.
        CHECK((p1[6] - p0[6]) * (p2[7] - p0[7]) - (p2[6] - p0[6]) * (p1[7] - p0[7]) < 0);
    }
}

static void check_cubes(void) {
    for (int b = SOFT; b < BLOCK_COUNT; ++b) {
        if (block_is_ladder(b)) continue; // not cubes: check_ladders
        if (b == LAMP || b == CACHE || b == BEACON) continue; // models: check_models, check_beacon
        if (block_is_machine(b)) continue; // drawn as one model, not by cell: check_machine
        const float half = 0.5f;
        world_fill(AIR);
        world_set_block(5, 5, 5, b);
        vx_chunk *c = &wrld.chunks[0];
        CHECK_INT(mesh_floats(c), 6 * FACE_FLOATS);
        float sum[3] = {0};
        for (size_t f = 0; f < c->mesh.count / FACE_FLOATS; ++f) {
            check_face(c->mesh.items + f * FACE_FLOATS, b, half);
            for (int a = 0; a < 3; ++a) sum[a] += (a + 1) * c->mesh.items[f * FACE_FLOATS + 3 + a];
        }
        for (int a = 0; a < 3; ++a) CHECK(sum[a] == 0); // opposite faces pair up
    }
}

// A lamp or a cache in the middle of the chunk meshes as its model: every box's six faces, within the cell plus the bounds.
static void check_models(void) {
    const struct { block_type b; model_id m; } cases[2] = { { LAMP, MODEL_LAMP }, { CACHE, MODEL_CACHE } };
    for (int i = 0; i < 2; ++i) {
        const model_def *def = &MODELS[cases[i].m];
        world_fill(AIR);
        world_set_block(5, 5, 5, cases[i].b);
        vx_chunk *c = &wrld.chunks[0];
        CHECK_INT(mesh_floats(c), (size_t)def->count * 36 * VERTEX_FLOATS);
        for (size_t k = 0; k < c->mesh.count; k += VERTEX_FLOATS)
            for (int a = 0; a < 3; ++a) {
                CHECK(c->mesh.items[k + a] >= 5 + def->lo[a] - 1e-5f);
                CHECK(c->mesh.items[k + a] <= 5 + def->hi[a] + 1e-5f);
            }
    }
    world_fill(AIR);
}

// The meshed beacon with a list entry of `colour` (-1: no entry).
static void beacon_mesh(int colour, vx_mesh *out) {
    world_fill(AIR);
    placed_beacons.count = 0;
    if (colour >= 0) {
        placed_beacon entry = { .pos = { 5, 5, 5 }, .colour = colour };
        nob_da_append(&placed_beacons, entry);
    }
    world_set_block(5, 5, 5, BEACON);
    vx_chunk *c = &wrld.chunks[0];
    CHECK_INT(mesh_floats(c), (size_t)MODELS[MODEL_BEACON].count * 36 * VERTEX_FLOATS);
    out->count = 0;
    for (size_t i = 0; i < c->mesh.count; ++i) nob_da_append(out, c->mesh.items[i]);
}

// Gem faces take the art of the entry's colour, 16 pixels apart; with no entry, which a valid state never has, the first.
static void check_beacon(void) {
    vx_mesh first = {0}, fourth = {0}, none = {0};
    beacon_mesh(0, &first);
    beacon_mesh(4, &fourth);
    beacon_mesh(-1, &none);
    CHECK_INT(fourth.count, first.count);
    int shifted = 0;
    for (size_t i = 0; i < first.count; i += VERTEX_FLOATS) {
        for (int k = 0; k < VERTEX_FLOATS; ++k) {
            if (k == 6) continue;
            CHECK(fourth.items[i + k] == first.items[i + k]);
        }
        const float du = fourth.items[i + 6] - first.items[i + 6];
        if (fabsf(du) > 1e-7f) { CHECK_NEAR(du, 4.0f * MODEL_GEM_STRIDE / ATLAS_W, 1e-6); ++shifted; }
    }
    CHECK(shifted > 0);
    CHECK_INT(none.count, first.count);
    for (size_t i = 0; i < first.count; ++i) CHECK(none.items[i] == first.items[i]);
    placed_beacons.count = 0;
    world_fill(AIR);
}

// The machine's 27 cells mesh to nothing, and rock against them shows no face there.
static void check_machine(void) {
    world_fill(AIR);
    for (int dz = 0; dz < 3; ++dz) for (int dy = 0; dy < 3; ++dy) for (int dx = 0; dx < 3; ++dx)
        world_write_block(10 + dx, 10 + dy, 10 + dz, dz < 2 ? MACHINE_BODY : dy > 0 ? MACHINE_SCREEN : dx == 1 ? MACHINE_KEYS : MACHINE_PANEL);
    vx_chunk *c = &wrld.chunks[0];
    CHECK_INT(mesh_floats(c), 0);
    world_write_block(13, 11, 11, STONE); // against the machine's +x side
    CHECK_INT(mesh_floats(c), 5 * FACE_FLOATS);
    for (size_t i = 0; i < c->mesh.count; i += VERTEX_FLOATS) {
        const float *p = c->mesh.items + i;
        CHECK(!(p[0] < 12.5f - 1e-4f && p[1] > 9.5f + 1e-4f && p[1] < 12.5f - 1e-4f && p[2] > 9.5f + 1e-4f && p[2] < 12.5f - 1e-4f));
        CHECK(p[3] != -1 || p[0] > 12.5f + 1e-4f); // no -x face at the machine's side
    }
    world_fill(AIR);
}

// The axis a ladder's rails run along, and the one it is thin along.
static const struct { block_type type; int run, thin; float lo[3], hi[3]; } ladders[6] = {
    { LADDER_PX, 1, 0, {  0.375f, -0.5f, -0.5f }, {  0.5f,   0.5f,  0.5f } },
    { LADDER_NX, 1, 0, { -0.5f,   -0.5f, -0.5f }, { -0.375f, 0.5f,  0.5f } },
    { LADDER_PZ, 1, 2, { -0.5f, -0.5f,  0.375f }, {  0.5f,   0.5f,  0.5f } },
    { LADDER_NZ, 1, 2, { -0.5f, -0.5f, -0.5f },   {  0.5f,   0.5f, -0.375f } },
    { BRIDGE_X, 0, 1, { -0.5f, 0.3125f, -0.5f },  {  0.5f,   0.5f,  0.5f } },
    { BRIDGE_Z, 2, 1, { -0.5f, 0.3125f, -0.5f },  {  0.5f,   0.5f,  0.5f } },
};

// One face of ladders[i] at (5, 5, 5). The art is known from probe-side numbers: rails at texels 2-3 and 12-13 along the
// whole tile, rungs on rows 1-2 of every four. BRIDGE_X's tile has the rails along u, the other five along v.
static void check_ladder_face(const float *face, int i) {
    const int run = ladders[i].run, thin = ladders[i].thin;
    const float *n = face + 3;
    int out = 0;
    while (n[out] == 0) ++out;
    CHECK_NEAR(dot(n, n), 1, 1e-6);

    float lo[3] = { 9, 9, 9 }, hi[3] = { -9, -9, -9 }, tlo[2] = { 999, 999 }, thi[2] = { -1, -1 };
    const int tile = (int)(face[7] * ATLAS_H / ATLAS_TILE_TEXELS) * ATLAS_TILES_PER_ROW + (int)(face[6] * ATLAS_W / ATLAS_TILE_TEXELS);
    CHECK(tile >= LADDER_PX - 1 && tile <= BRIDGE_Z - 1);
    for (int k = 0; k < 6; ++k) {
        const float *p = face + k * VERTEX_FLOATS;
        for (int a = 0; a < 3; ++a) { lo[a] = fminf(lo[a], p[a] - 5); hi[a] = fmaxf(hi[a], p[a] - 5); CHECK(p[3 + a] == n[a]); }
        const float texel[2] = { p[6] * ATLAS_W - tile % 8 * 16, p[7] * ATLAS_H - tile / 8 * 16 };
        for (int c = 0; c < 2; ++c) { tlo[c] = fminf(tlo[c], texel[c]); thi[c] = fmaxf(thi[c], texel[c]); }
    }
    for (int a = 0; a < 3; ++a) {
        // The faces beside the rails sit on them, two texels in from the cell's sides. The others are the box's.
        const float side = out != run && out != thin ? n[out] * 0.375f : n[out] > 0 ? ladders[i].hi[a] : ladders[i].lo[a];
        const float slack = out != run && out != thin ? 0.002f : 1e-5f; // the UV inset shifts the rails a little
        CHECK_NEAR(lo[a], a == out ? side : ladders[i].lo[a], slack);
        CHECK_NEAR(hi[a], a == out ? side : ladders[i].hi[a], slack);
    }

    for (int t = 0; t < 2; ++t) {
        const float *p0 = face + 3 * t * VERTEX_FLOATS, *p1 = p0 + VERTEX_FLOATS, *p2 = p1 + VERTEX_FLOATS;
        float e1[3], e2[3], facing[3];
        for (int a = 0; a < 3; ++a) { e1[a] = p1[a] - p0[a]; e2[a] = p2[a] - p0[a]; }
        cross(e1, e2, facing);
        CHECK(dot(facing, n) > 0);
    }

    // Which texel coordinate grows along the rails: u on BRIDGE_X's tile, v on the others.
    const int rail = tile == BRIDGE_X - 1 ? 0 : 1, over = 1 - rail;
    for (int k = 1; k < 6; ++k) {
        const float *p = face, *q = face + k * VERTEX_FLOATS;
        if (out != run && p[run] != q[run]) CHECK(fabsf(p[6 + rail] - q[6 + rail]) > 12.0f / (rail ? ATLAS_H : ATLAS_W)); // most of the tile along the rails
        if (out != run && p[run] == q[run]) CHECK(p[6 + rail] == q[6 + rail]);
    }
    // The wide faces show the whole tile, the edges beside the rails a rail, and the ends the two rails cut across.
    float want_lo[2] = { 0, 0 }, want_hi[2] = { 16, 16 };
    if (out == run)       { want_lo[rail] = 3; want_hi[rail] = 5; }
    else if (out != thin) { want_lo[over] = 2; want_hi[over] = 4; }
    for (int c = 0; c < 2; ++c) {
        CHECK(tlo[c] > want_lo[c]); CHECK(tlo[c] < want_lo[c] + 0.1f);
        CHECK(thi[c] < want_hi[c]); CHECK(thi[c] > want_hi[c] - 0.1f);
    }
}

static void check_ladders(void) {
    for (int i = 0; i < 6; ++i) {
        world_fill(AIR);
        world_set_block(5, 5, 5, ladders[i].type);
        vx_chunk *c = &wrld.chunks[0];
        CHECK_INT(mesh_floats(c), 6 * FACE_FLOATS);
        float sum[3] = {0};
        for (size_t f = 0; f < c->mesh.count / FACE_FLOATS; ++f) {
            check_ladder_face(c->mesh.items + f * FACE_FLOATS, i);
            for (int a = 0; a < 3; ++a) sum[a] += (a + 1) * c->mesh.items[f * FACE_FLOATS + 3 + a];
        }
        for (int a = 0; a < 3; ++a) CHECK(sum[a] == 0);

        // Joined along the rails, two cells lose the ends that meet. Side by side, or beside another type, they keep everything.
        const block_type other = ladders[i].type == LADDER_PX ? LADDER_NX : LADDER_PX;
        for (int axis = 0; axis < 3; ++axis) {
            int next[3] = { 5, 5, 5 };
            ++next[axis];
            world_set_block(next[0], next[1], next[2], ladders[i].type);
            CHECK_INT(mesh_floats(c), (axis == ladders[i].run ? 10 : 12) * FACE_FLOATS);
            for (size_t f = 0; axis == ladders[i].run && f < c->mesh.count / FACE_FLOATS; ++f) {
                const float *p = c->mesh.items + f * FACE_FLOATS;
                if (p[3 + axis] != 0) CHECK_NEAR(p[axis], p[3 + axis] > 0 ? 6.5 : 4.5, 1e-5); // only the far ends are left
            }
            world_set_block(next[0], next[1], next[2], other);
            CHECK_INT(mesh_floats(c), 12 * FACE_FLOATS);
            world_set_block(next[0], next[1], next[2], AIR);
        }
    }
}

// Checks that a change at (x, z) left alone the mesh of every chunk that world_affected_chunks doesn't name. `before` has
// the sizes from before the change.
static void check_affected(const size_t before[GRID_AREA], int x, int z) {
    vx_chunk *affected[3];
    const size_t n = world_affected_chunks(x, z, affected);
    for (int i = 0; i < GRID_AREA; ++i) {
        bool listed = false;
        for (size_t k = 0; k < n; ++k) listed |= affected[k] == &wrld.chunks[i];
        if (!listed) CHECK_INT(mesh_floats(&wrld.chunks[i]), before[i]);
    }
}

// Bridges across a chunk border: the joint there is hidden from both sides, and placing or removing either cell is
// re-meshed in both chunks.
static void check_bridge_borders(void) {
    for (int axis = 0; axis < 3; axis += 2) {
        const block_type bridge = axis == 0 ? BRIDGE_X : BRIDGE_Z;
        vx_chunk *low = &wrld.chunks[0], *high = &wrld.chunks[axis == 0 ? 1 : WORLD_SIZE];
        for (int added = 63; added <= 64; ++added) {
            int at[3] = { 10, 20, 10 }, there[3] = { 10, 20, 10 };
            at[axis] = added; there[axis] = 127 - added;
            size_t before[GRID_AREA];
            world_fill(AIR);
            world_set_block(there[0], there[1], there[2], bridge);
            CHECK_INT(mesh_floats(low) + mesh_floats(high), 6 * FACE_FLOATS);
            for (int i = 0; i < GRID_AREA; ++i) before[i] = mesh_floats(&wrld.chunks[i]);
            world_set_block(at[0], at[1], at[2], bridge);
            CHECK_INT(mesh_floats(low), 5 * FACE_FLOATS); CHECK_INT(mesh_floats(high), 5 * FACE_FLOATS);
            check_affected(before, at[0], at[2]);
            for (int i = 0; i < GRID_AREA; ++i) before[i] = mesh_floats(&wrld.chunks[i]);
            world_set_block(at[0], at[1], at[2], AIR);
            CHECK_INT(mesh_floats(low) + mesh_floats(high), 6 * FACE_FLOATS);
            check_affected(before, at[0], at[2]);
        }
    }
}

static void check_neighbours(void) {
    vx_chunk *c = &wrld.chunks[0];

    // Rock and the object beside it both keep all six faces.
    const block_type objects[8] = { LAMP, CACHE, LADDER_PX, LADDER_NX, LADDER_PZ, LADDER_NZ, BRIDGE_X, BRIDGE_Z };
    for (int i = 0; i < 8; ++i) {
        // A model's faces are its boxes' six each; a ladder's or bridge's are six in all.
        const int model = i == 0 ? MODEL_LAMP : i == 1 ? MODEL_CACHE : -1;
        const int object_faces = model < 0 ? 6 : MODELS[model].count * 6;
        world_fill(AIR);
        world_set_block(5, 5, 5, STONE);
        world_set_block(6, 5, 5, objects[i]);
        CHECK_INT(mesh_floats(c), (6 + object_faces) * FACE_FLOATS);

        // Walled in, the object still has six and each wall around it has one.
        world_fill(STONE);
        world_set_block(5, 5, 5, objects[i]);
        CHECK_INT(mesh_floats(c), (6 + object_faces) * FACE_FLOATS);
    }

    world_fill(AIR);
    world_set_block(5, 5, 5, STONE);
    world_set_block(6, 5, 5, AGATE_HARD);
    CHECK_INT(mesh_floats(c), 10 * FACE_FLOATS); // the two touching faces are hidden
}

// A hole on either side of a chunk border gets five walls from its own chunk and one from the chunk next door.
static void check_borders(void) {
    for (int axis = 0; axis < 3; axis += 2) {
        vx_chunk *low = &wrld.chunks[0], *high = &wrld.chunks[axis == 0 ? 1 : WORLD_SIZE];
        for (int side = 63; side <= 64; ++side) {
            int at[3] = { 10, 20, 30 };
            at[axis] = side;
            world_fill(STONE);
            world_set_block(at[0], at[1], at[2], AIR);
            CHECK_INT(mesh_floats(low), (side == 63 ? 5 : 1) * FACE_FLOATS);
            CHECK_INT(mesh_floats(high), (side == 64 ? 5 : 1) * FACE_FLOATS);
        }
    }
}

// The buffer that a release keeps must reach the next chunk empty, and leave the first chunk for good.
static void check_release(void) {
    vx_chunk *a = &wrld.chunks[0], *b = &wrld.chunks[1];
    world_fill(AIR);
    world_set_block(5, 5, 5, STONE); world_set_block(9, 5, 5, STONE);
    world_set_block(70, 5, 5, STONE);
    chunk_mesh_release(b); // it may hold a mesh from an earlier check
    CHECK_INT(mesh_floats(a), 12 * FACE_FLOATS);
    const float *buffer = a->mesh.items;
    chunk_mesh_release(a);
    CHECK_INT(a->mesh.count, 0); CHECK(a->mesh.items == NULL);
    chunk_mesh(b);
    CHECK(b->mesh.items == buffer); CHECK_INT(b->mesh.count, 6 * FACE_FLOATS);
    CHECK_INT(a->mesh.count, 0); CHECK(a->mesh.items == NULL);
    for (size_t i = 0; i < b->mesh.count; i += VERTEX_FLOATS) CHECK_NEAR(b->mesh.items[i], 6, 0.51); // x of its own block
    chunk_mesh_release(b);
}

static void check_world_edges(void) {
    world_fill(STONE);
    CHECK_INT(world_faces(), 0);
    CHECK_INT(world_get_block(-1, 5, 5), AIR); // only the mesher sees rock out there

    // Opposite corner blocks show only the three faces that look inward.
    const int last[3] = { WORLD_BLOCKS - 1, CHUNK_SIZE - 1, WORLD_BLOCKS - 1 };
    world_fill(AIR);
    world_set_block(0, 0, 0, BOUNDARY);
    CHECK_INT(world_faces(), 3);
    world_set_block(last[0], last[1], last[2], BOUNDARY);
    CHECK_INT(world_faces(), 6);
    for (int f = 0; f < 3; ++f) for (int a = 0; a < 3; ++a) {
        CHECK(wrld.chunks[0].mesh.items[f * FACE_FLOATS + 3 + a] >= 0);
        CHECK(wrld.chunks[GRID_AREA - 1].mesh.items[f * FACE_FLOATS + 3 + a] <= 0);
    }

    world_generate(WORLD_SEED);
    printf("generated world: %zu vertices\n", world_faces() * 6);
}

int main(void) {
    CHECK_INT(VERTEX_FLOATS, 8);
    if (VERTEX_FLOATS != 8) PROBE_END(); // the checks below read the UV
    check_cubes();
    check_models();
    check_beacon();
    check_machine();
    check_ladders();
    check_bridge_borders();
    check_neighbours();
    check_borders();
    check_release();
    check_world_edges();
    PROBE_END();
}
