#include "probe.h"

static vec3s along(int axis, float v) { vec3s p = { 0 }; p.raw[axis] = v; return p; }

static void check_hit(voxel_hit h, int x, int y, int z, int nx, int ny, int nz) {
    CHECK(h.hit);
    CHECK_INT(h.block[0], x); CHECK_INT(h.block[1], y); CHECK_INT(h.block[2], z);
    CHECK_INT(h.normal[0], nx); CHECK_INT(h.normal[1], ny); CHECK_INT(h.normal[2], nz);
}

static void check_box(block_type b, vec3s want_lo, vec3s want_hi) {
    float lo[3], hi[3];
    block_box(b, lo, hi);
    for (int a = 0; a < 3; ++a) { CHECK_NEAR(lo[a], want_lo.raw[a], 1e-6); CHECK_NEAR(hi[a], want_hi.raw[a], 1e-6); }
}

static void check_cube_box(block_type b, float half) {
    check_box(b, (vec3s){ -half, -half, -half }, (vec3s){ half, half, half });
}

// A lamp or a cache in the middle of an air pocket in rock, whose walls are 3 cells away.
static void check_small_cube(block_type b, float half) {
    const vec3s centre = { 30, 30, 30 };
    world_fill(STONE);
    for (int z = 28; z <= 32; ++z) for (int y = 28; y <= 32; ++y) for (int x = 28; x <= 32; ++x) world_set_block(x, y, z, AIR);
    world_set_block(30, 30, 30, b);
    check_cube_box(b, half);

    for (int axis = 0; axis < 3; ++axis) for (int sign = -1; sign <= 1; sign += 2) {
        const vec3s dir = along(axis, sign), start = glms_vec3_sub(centre, along(axis, 2 * sign));
        const vec3s wall = glms_vec3_add(centre, along(axis, 3 * sign));
        int n[3] = { 0 }; n[axis] = -sign;

        check_hit(world_raycast(start, dir, 6), 30, 30, 30, n[0], n[1], n[2]);
        // The hit counts from the cube's face, not from the cell's.
        CHECK(world_raycast(start, dir, 2 - half + 0.01f).hit);
        CHECK(!world_raycast(start, dir, 2 - half - 0.01f).hit);

        // Just inside the cube's edge, then just beside it: the rock behind.
        for (int side = 1; side <= 2; ++side) for (int s = -1; s <= 1; s += 2) {
            const int across = (axis + side) % 3;
            check_hit(world_raycast(glms_vec3_add(start, along(across, s * (half - 0.01f))), dir, 6),
                      30, 30, 30, n[0], n[1], n[2]);
            check_hit(world_raycast(glms_vec3_add(start, along(across, s * (half + 0.01f))), dir, 6),
                      wall.x, wall.y, wall.z, n[0], n[1], n[2]);
        }

        // From inside the cell but outside the cube: towards it, and away from it.
        const vec3s near = glms_vec3_sub(centre, along(axis, 0.4f * sign));
        check_hit(world_raycast(near, dir, 6), 30, 30, 30, n[0], n[1], n[2]);
        check_hit(world_raycast(near, glms_vec3_negate(dir), 6),
                  60 - wall.x, 60 - wall.y, 60 - wall.z, -n[0], -n[1], -n[2]);

        check_hit(world_raycast(centre, dir, 6), 30, 30, 30, 0, 0, 0); // from inside the cube

        check_hit(world_raycast_solid(start, dir, 6), wall.x, wall.y, wall.z, n[0], n[1], n[2]);
        check_hit(world_raycast_solid(centre, dir, 6), wall.x, wall.y, wall.z, n[0], n[1], n[2]);
    }

    // Diagonal, aimed at a point on the cube's -X face, then passing through the cell beside the cube.
    const vec3s dir = glms_vec3_normalize((vec3s){ 1, 0.5f, 0.25f });
    const vec3s face = { 30 - half, 30, 30 };
    check_hit(world_raycast(glms_vec3_sub(face, glms_vec3_scale(dir, 1.5f)), dir, 6), 30, 30, 30, -1, 0, 0);
    const vec3s beside = { 30, 30 + 0.45f, 30 };
    const vec3s start = glms_vec3_sub(beside, glms_vec3_scale(dir, 1.5f));
    voxel_hit h = world_raycast(start, dir, 6), behind = world_raycast_solid(start, dir, 6);
    CHECK(h.hit && world_get_block(h.block[0], h.block[1], h.block[2]) == STONE);
    check_hit(h, behind.block[0], behind.block[1], behind.block[2], behind.normal[0], behind.normal[1], behind.normal[2]);
}

// Three kinds of agate, one per rock tier.
static void check_agate_types(void) {
    static const block_type rocks[3] = { SOFT, STONE, HARD }, agates[3] = { AGATE_SOFT, AGATE_STONE, AGATE_HARD };
    for (int tier = 0; tier < 3; ++tier) {
        CHECK_INT(block_rock_tier(rocks[tier]), tier); CHECK_INT(block_rock_tier(agates[tier]), tier);
        CHECK_INT(agate_for_rock(rocks[tier]), agates[tier]);
    }
    int kinds = 0;
    for (int b = AIR; b < BLOCK_COUNT; ++b) {
        bool rock = b == SOFT || b == STONE || b == HARD;
        bool agate = b == AGATE_SOFT || b == AGATE_STONE || b == AGATE_HARD;
        CHECK_INT(block_is_agate(b), agate);
        kinds += agate;
        if (!rock) CHECK_INT(agate_for_rock(b), AIR); // agate included: it never turns into another kind
        if (!rock && !agate) CHECK_INT(block_rock_tier(b), -1);
        if (agate) { CHECK(block_solid(b)); CHECK(!block_is_machine(b)); check_cube_box(b, 0.5f); }
    }
    CHECK_INT(kinds, 3);
    // The tile is the block's number less one, so these places are the atlas's layout.
    CHECK_INT(AGATE_SOFT, 4); CHECK_INT(AGATE_STONE, 12); CHECK_INT(AGATE_HARD, 13);
}

static void check_ladder_boxes(void) {
    const float panel = 0.5f - 2 / 16.0f, slab = 0.5f - 3 / 16.0f;
    check_box(LADDER_PX, (vec3s){ panel, -0.5f, -0.5f }, (vec3s){ 0.5f, 0.5f, 0.5f });
    check_box(LADDER_NX, (vec3s){ -0.5f, -0.5f, -0.5f }, (vec3s){ -panel, 0.5f, 0.5f });
    check_box(LADDER_PZ, (vec3s){ -0.5f, -0.5f, panel }, (vec3s){ 0.5f, 0.5f, 0.5f });
    check_box(LADDER_NZ, (vec3s){ -0.5f, -0.5f, -0.5f }, (vec3s){ 0.5f, 0.5f, -panel });
    check_box(BRIDGE_X, (vec3s){ -0.5f, slab, -0.5f }, (vec3s){ 0.5f, 0.5f, 0.5f });
    check_box(BRIDGE_Z, (vec3s){ -0.5f, slab, -0.5f }, (vec3s){ 0.5f, 0.5f, 0.5f });
}

// A cell at (30, 30, 30) with air on every side, in rock.
static void pocket(block_type b) {
    world_fill(STONE);
    for (int z = 29; z <= 31; ++z) for (int y = 29; y <= 31; ++y) for (int x = 29; x <= 31; ++x) world_set_block(x, y, z, AIR);
    world_set_block(30, 30, 30, b);
}

static void check_aim_at_panels(void) {
    const struct { block_type type; int axis, sign; } panels[4] = {
        { LADDER_PX, 0, 1 }, { LADDER_NX, 0, -1 }, { LADDER_PZ, 2, 1 }, { LADDER_NZ, 2, -1 },
    };
    for (int i = 0; i < 4; ++i) {
        const int axis = panels[i].axis, sign = panels[i].sign, across = 2 - axis;
        const vec3s wall = along(axis, sign), centre = { 30, 30, 30 };
        int n[3] = { 0 }; n[axis] = -sign;
        pocket(panels[i].type);
        // From the front, the panel is at the far side of its cell. From the wall's side, at the near one.
        const vec3s front = glms_vec3_sub(centre, wall), behind = glms_vec3_add(centre, wall);
        check_hit(world_raycast(front, wall, 6), 30, 30, 30, n[0], n[1], n[2]);
        CHECK(world_raycast(front, wall, 1.375f + 0.01f).hit); CHECK(!world_raycast(front, wall, 1.375f - 0.01f).hit);
        check_hit(world_raycast(behind, glms_vec3_negate(wall), 6), 30, 30, 30, -n[0], -n[1], -n[2]);
        CHECK(!world_raycast(behind, glms_vec3_negate(wall), 0.5f - 0.01f).hit);
        // Through the cell but past the panel, level and straight down: the rock behind.
        voxel_hit h = world_raycast(glms_vec3_sub(centre, along(across, 1)), along(across, 1), 6);
        CHECK(h.hit); CHECK_INT(h.block[across], 32);
        h = world_raycast((vec3s){ 30, 31, 30 }, along(1, -1), 6);
        CHECK(h.hit); CHECK_INT(h.block[1], 28);
        // Down onto the panel's narrow top.
        const vec3s over = glms_vec3_add(glms_vec3_add(centre, glms_vec3_scale(wall, 0.45f)), along(1, 1));
        check_hit(world_raycast(over, along(1, -1), 6), 30, 30, 30, 0, 1, 0);
        // Standing in the cell, looking at the wall and away from it.
        check_hit(world_raycast(centre, wall, 6), 30, 30, 30, n[0], n[1], n[2]);
        h = world_raycast(centre, glms_vec3_negate(wall), 6);
        CHECK(h.hit); CHECK_INT(h.block[axis], 30 - 2 * sign);
        h = world_raycast_solid(front, wall, 6);
        CHECK(h.hit); CHECK_INT(h.block[axis], 30 + 2 * sign);
    }
}

static void check_aim_at_bridges(void) {
    for (int b = BRIDGE_X; b <= BRIDGE_Z; ++b) {
        pocket(b);
        check_hit(world_raycast((vec3s){ 30, 31, 30 }, along(1, -1), 6), 30, 30, 30, 0, 1, 0);
        CHECK(!world_raycast((vec3s){ 30, 31, 30 }, along(1, -1), 0.49f).hit);
        check_hit(world_raycast((vec3s){ 30, 29, 30 }, along(1, 1), 6), 30, 30, 30, 0, -1, 0);
        CHECK(!world_raycast((vec3s){ 30, 29, 30 }, along(1, 1), 1.30f).hit);
        CHECK(world_raycast((vec3s){ 30, 29, 30 }, along(1, 1), 1.32f).hit);
        for (int axis = 0; axis < 3; axis += 2) {
            int n[3] = { 0 }; n[axis] = -1;
            vec3s from = glms_vec3_sub((vec3s){ 30, 30.4f, 30 }, along(axis, 1));
            check_hit(world_raycast(from, along(axis, 1), 6), 30, 30, 30, n[0], n[1], n[2]);
            from.y = 30.3f; // under the slab
            voxel_hit h = world_raycast(from, along(axis, 1), 6);
            CHECK(h.hit); CHECK_INT(h.block[axis], 32);
        }
    }
}

int main(void) {
    check_agate_types();
    CHECK(!block_solid(AIR)); CHECK(!block_solid(LAMP)); CHECK(!block_solid(CACHE));
    CHECK(block_solid(SOFT)); CHECK(block_solid(BOUNDARY)); CHECK(block_solid(MACHINE_SCREEN));
    CHECK(block_is_machine(MACHINE_KEYS)); CHECK(!block_is_machine(STONE));
    world_fill(STONE);
    world_set_block(10, 10, 10, AIR);
    voxel_hit h = world_raycast((vec3s){10, 10, 10}, (vec3s){1, 0, 0}, 6.0f);
    CHECK(h.hit); CHECK_INT(h.block[0], 11); CHECK_INT(h.normal[0], -1);
    world_set_block(11, 10, 10, LAMP);          // non-solid but targetable
    h = world_raycast((vec3s){10, 10, 10}, (vec3s){1, 0, 0}, 6.0f);
    CHECK_INT(h.block[0], 11);
    for (int b = SOFT; b < BLOCK_COUNT; ++b) if (block_solid(b)) check_cube_box(b, 0.5f);
    check_small_cube(LAMP, 0.15f);
    check_small_cube(CACHE, 0.25f);
    check_ladder_boxes();
    check_aim_at_panels();
    check_aim_at_bridges();
    PROBE_END();
}
