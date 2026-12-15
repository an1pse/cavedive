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
enum { AIR, SOLID };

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

extern vx_world wrld;

extern void world_generate(void);
extern block_type world_get_block(int x, int y, int z);
extern vec3s world_spawn_point(void);

extern void chunk_mesh(vx_chunk *chunk);
extern void vixx_mesh_buffer_create(vx_chunk *chunk);

#endif // VIXX_H
