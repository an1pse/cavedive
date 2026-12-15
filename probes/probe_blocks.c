#include "probe.h"

int main(void) {
    CHECK(!block_solid(AIR)); CHECK(!block_solid(LAMP)); CHECK(!block_solid(CACHE));
    CHECK(block_solid(SOFT)); CHECK(block_solid(AGATE)); CHECK(block_solid(BOUNDARY)); CHECK(block_solid(MACHINE_SCREEN));
    CHECK(block_is_machine(MACHINE_KEYS)); CHECK(!block_is_machine(STONE));
    world_fill(STONE);
    world_set_block(10, 10, 10, AIR);
    voxel_hit h = world_raycast((vec3s){10, 10, 10}, (vec3s){1, 0, 0}, 6.0f);
    CHECK(h.hit); CHECK_INT(h.block[0], 11); CHECK_INT(h.normal[0], -1);
    world_set_block(11, 10, 10, LAMP);          // non-solid but targetable
    h = world_raycast((vec3s){10, 10, 10}, (vec3s){1, 0, 0}, 6.0f);
    CHECK_INT(h.block[0], 11);
    PROBE_END();
}
