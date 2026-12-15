#ifndef VIXX_H
#define VIXX_H

#include <stdint.h>
#include "winrend.h"
#include "nob.h"

#define CHUNK_SIZE 64
#define CHUNK_VOLUME (CHUNK_SIZE*CHUNK_SIZE*CHUNK_SIZE)
#define WORLD_SIZE 8
#define GRID_AREA (WORLD_SIZE*WORLD_SIZE)
#define WORLD_BLOCKS (WORLD_SIZE*CHUNK_SIZE)

// Mesh vertex: chunk-local position (3) + normal (3).
#define VERTEX_FLOATS 6

typedef uint8_t block_type;
enum {
    AIR, SOFT, STONE, HARD, AGATE, BOUNDARY, LAMP, CACHE,
    MACHINE_BODY, MACHINE_SCREEN, MACHINE_PANEL, MACHINE_KEYS,
    BLOCK_COUNT
};

#define BLOCK_INDEX(x, y, z) ((x) + CHUNK_SIZE * ((y) + CHUNK_SIZE * (z)))

typedef struct {
    vec3s min;
    vec3s max;
} vx_bounding_box;

typedef struct {
    block_type blocks[CHUNK_VOLUME];
    struct {
        float *items;
        size_t count;
        size_t capacity;
    } mesh; // CPU-side vertices; freed once uploaded
    vx_bounding_box bounding_box;
    GLuint VAO, VBO;
    GLsizei vertex_count;
    vec3s chunk_pos; // world position of block (0, 0, 0)
} vx_chunk;

typedef struct {
    vx_chunk *chunks; // GRID_AREA chunks, indexed cz * WORLD_SIZE + cx
} vx_world;

typedef struct {
    bool hit;
    int block[3];  // world coordinates of the first solid block along the ray
    int normal[3]; // face the ray entered through; zero if the ray started inside the block
} voxel_hit;

typedef struct {
    vec3s position; // centre of the feet
    vec3s velocity;
    bool on_ground;
    bool flying;
} player_state;

extern vx_world wrld;
extern player_state player;

extern void world_generate(void);
extern void world_fill(block_type b);
extern bool block_solid(block_type b);
extern bool block_is_machine(block_type b);
extern block_type world_get_block(int x, int y, int z);
extern vec3s world_spawn_point(void);
extern bool world_set_block(int x, int y, int z, block_type block);
extern voxel_hit world_raycast(vec3s origin, vec3s dir, float max_dist);
extern size_t world_affected_chunks(int x, int z, vx_chunk *out[3]);

extern void chunk_mesh(vx_chunk *chunk);
extern void chunk_upload(vx_chunk *chunk);

extern void player_spawn(vec3s feet);
extern void player_place_eye(vec3s eye);
extern void player_update(float dt);
extern void player_physics(float dt);
extern bool player_overlaps_block(int x, int y, int z);

#endif // VIXX_H
