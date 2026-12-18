#include "probe.h"

static game_state g;

static voxel_hit hit_at(int x, int y, int z, int nx, int ny, int nz) {
    return (voxel_hit){ .hit = true, .block = { x, y, z }, .normal = { nx, ny, nz } };
}

// Solid rock with an air room x 10..20, y 10..14, z 10..20, no beacons placed, eight in stock, the player far away.
static void reset(void) {
    world_fill(STONE);
    light_init();
    placed_beacons.count = 0;
    game_new(&g); g.beacons = 8;
    for (int z = 10; z <= 20; ++z) for (int y = 10; y <= 14; ++y) for (int x = 10; x <= 20; ++x) world_set_block(x, y, z, AIR);
    player_spawn((vec3s){ 400, 30, 400 });
}

static void test_place_and_take(void) {
    reset();
    voxel_hit h = hit_at(12, 9, 12, 0, 1, 0);
    CHECK(beacon_can_place(&g, &h)); CHECK(beacon_place(&g, &h));
    CHECK(world_get_block(12, 10, 12) == BEACON); CHECK_INT(beacon_colour_at(12, 10, 12), 0); CHECK_INT(g.beacons, 7);
    CHECK_INT(light_get(LIGHT_FIXED, 12, 10, 12), 0); // lights nothing
    for (int i = 1; i < 6; ++i) {
        h = hit_at(12 + i, 9, 14, 0, 1, 0); CHECK(beacon_place(&g, &h)); CHECK_INT(beacon_colour_at(12 + i, 10, 14), i);
    }
    CHECK(beacons_consistent());
    // taking frees the colour; aiming at nothing placeable is refused
    CHECK(beacon_take(&g, 14, 10, 14)); CHECK(world_get_block(14, 10, 14) == AIR); CHECK_INT(g.beacons, 3);
    CHECK(beacons_consistent());
    h = hit_at(12, 9, 18, 0, 1, 0); CHECK(beacon_place(&g, &h)); CHECK_INT(beacon_colour_at(12, 10, 18), 2);
    h = hit_at(20, 20, 20, 0, 1, 0); CHECK(!beacon_can_place(&g, &h)); // inside rock: no free cell
    CHECK(!beacon_take(&g, 15, 12, 15)); // nothing there
    // digging a beacon with a lamp in hand returns it
    game_select(&g, HELD_LAMP); dig_state d = {0}; h = hit_at(12, 10, 12, 0, 1, 0);
    int before = g.beacons;
    dig_result r = DIG_NONE; for (int i = 0; i < 5 && r != DIG_BROKE; ++i) r = dig_step(&d, &g, &h, true, 0.1f);
    CHECK(r == DIG_BROKE); CHECK_INT(beacon_colour_at(12, 10, 12), -1); CHECK_INT(g.beacons, before + 1);
    CHECK(beacons_consistent());
    // the last beacon in hand switches to the tool
    game_new(&g); g.beacons = 1; game_select(&g, HELD_BEACON); h = hit_at(16, 9, 16, 0, 1, 0);
    CHECK(beacon_place(&g, &h)); CHECK(g.held == HELD_TOOL); CHECK_INT(g.beacons, 0);
    h = hit_at(17, 9, 16, 0, 1, 0); CHECK(!beacon_can_place(&g, &h)); // no stock
}

static void test_limit(void) {
    reset();
    for (int i = 0; i < 6; ++i) { voxel_hit h = hit_at(11 + i, 9, 11, 0, 1, 0); CHECK(beacon_place(&g, &h)); }
    int before = g.beacons; voxel_hit h = hit_at(19, 9, 19, 0, 1, 0);
    CHECK(!beacon_can_place(&g, &h)); CHECK(!beacon_place(&g, &h)); CHECK_INT(g.beacons, before); CHECK(world_get_block(19, 10, 19) == AIR);
    CHECK_INT((long long)placed_beacons.count, 6);
    // dig one up: the next takes its colour, the lowest free
    CHECK(beacon_take(&g, 13, 10, 11)); // colour 2
    h = hit_at(19, 9, 19, 0, 1, 0); CHECK(beacon_place(&g, &h)); CHECK_INT(beacon_colour_at(19, 10, 19), 2);
    CHECK(beacons_consistent());
    CHECK_INT(beacon_colour_at(18, 10, 18), -1);
}

int main(void) {
    test_place_and_take();
    test_limit();
    PROBE_END();
}
