#ifndef VIXX_H
#define VIXX_H

#include "winrend.h"
#include "nob.h"

#define CHUNK_SIZE 64
#define WORLD_SIZE 8
#define GRID_AREA WORLD_SIZE*WORLD_SIZE

typedef enum {
    AIR,
    SOLID
} block_type;

typedef struct {
    vec3s min;
    vec3s max;
} vx_bounding_box;

typedef struct {
    block_type *mesh_data;
    struct {
        float *items;
        size_t count;
        size_t capacity;
    } mesh;
    vx_bounding_box bounding_box;
    GLuint VAO, VBO;
    vec3s chunk_pos;
} vx_chunk;

typedef struct {
    vx_chunk *chunks;
} vx_world;

extern vx_world wrld;

extern void vx_world_clanker_chunker(void);
extern void vixx_mesh_buffer_create(vx_chunk *chunk);

#endif // VIXX_H
