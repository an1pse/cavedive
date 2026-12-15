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

    // A solid block beside a lamp keeps all six faces; the lamp cell emits nothing.
    world_fill(AIR);
    world_set_block(5, 5, 5, STONE);
    world_set_block(6, 5, 5, LAMP);
    vx_chunk *c = &wrld.chunks[0];
    chunk_mesh(c);
    CHECK_INT(c->mesh.count, 6 * 6 * VERTEX_FLOATS);
    PROBE_END();
}
