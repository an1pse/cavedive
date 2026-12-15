#include <math.h>
#include "gfx.h"

// Warm light wavers as the sum of two sine waves. Speeds are in radians per second.
#define FLICKER_SLOW_AMOUNT 0.025f
#define FLICKER_SLOW_SPEED  10.3f
#define FLICKER_FAST_AMOUNT 0.02f
#define FLICKER_FAST_SPEED  23.7f
#define FLICKER_FAST_PHASE  1.3f

static const float crosshair[] = {
    0.03f, 0.0f,
   -0.03f, 0.0f,
    0.0f,  0.03f,
    0.0f, -0.03f
};

static GLuint xh_vao;
static GLuint xh_vbo;
static GLuint xh_shader;

extern void crosshair_init(void) {
    xh_shader = crosshair_shader_create();

    glGenVertexArrays(1, &xh_vao);
    glGenBuffers(1, &xh_vbo);

    glBindVertexArray(xh_vao);
    glBindBuffer(GL_ARRAY_BUFFER, xh_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(crosshair), crosshair, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
}

static void crosshair_draw(void) {
    glUseProgram(xh_shader);
    glBindVertexArray(xh_vao);
    glDrawArrays(GL_LINES, 0, 4);
}

// Uploads chunk->mesh to the GPU, creating the chunk's buffers on first use, then frees the CPU copy.
extern void chunk_upload(vx_chunk *chunk) {
    if (!chunk->VAO) {
        glGenVertexArrays(1, &chunk->VAO);
        glGenBuffers(1, &chunk->VBO);
        glBindVertexArray(chunk->VAO);
        glBindBuffer(GL_ARRAY_BUFFER, chunk->VBO);

        // Voxel Vertices
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)0);

        // Voxel Normals
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(3 * sizeof(float)));

        // Atlas UVs
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(6 * sizeof(float)));
    }

    glBindBuffer(GL_ARRAY_BUFFER, chunk->VBO);
    glBufferData(GL_ARRAY_BUFFER, chunk->mesh.count * sizeof(float),
            chunk->mesh.items, GL_STATIC_DRAW);

    chunk->vertex_count = (GLsizei)(chunk->mesh.count / VERTEX_FLOATS);
    da_free(chunk->mesh);
    chunk->mesh.items = NULL;
    chunk->mesh.count = chunk->mesh.capacity = 0;
}

static bool planes_bb_check(vec4s *planes, vx_bounding_box bb) {
    for (size_t i = 0; i < 6; ++i) {
        vec3s plane = (vec3s){ planes[i].x, planes[i].y, planes[i].z };
        float d = planes[i].w;
        vec3s p_vertex = bb.min;

        if (plane.x >= 0.0f) p_vertex.x = bb.max.x;
        if (plane.y >= 0.0f) p_vertex.y = bb.max.y;
        if (plane.z >= 0.0f) p_vertex.z = bb.max.z;

        float out = glms_vec3_dot(plane, p_vertex) + d;
        if (out < 0.0f) return false;
    }
    return true;
}

// Takes game time, not wall clock, so captures are repeatable.
static float lamp_flicker(float t) {
    return 1.0f + FLICKER_SLOW_AMOUNT * sinf(t * FLICKER_SLOW_SPEED)
                + FLICKER_FAST_AMOUNT * sinf(t * FLICKER_FAST_SPEED + FLICKER_FAST_PHASE);
}

extern void draw(shader_interface *shader_interface, float game_time) {
    const float z_near = 0.1f;
    const float z_far  = 100.0f;

    camera.transforms.projection = glms_perspective(camera.fovy, window_aspect(), z_near, z_far);
    vec3s center                 = glms_vec3_add(camera.position, camera.front);
    camera.transforms.view       = glms_lookat(camera.position, center, camera.up);

    update_frustum();

    glUseProgram(shader_interface->shader);
    glUniformMatrix4fv(shader_interface->uniforms.projection, 1, GL_FALSE,
            (const GLfloat *)&camera.transforms.projection);
    glUniformMatrix4fv(shader_interface->uniforms.view, 1, GL_FALSE,
            (const GLfloat *)&camera.transforms.view);
    glUniform1f(shader_interface->uniforms.flicker, lamp_flicker(game_time));

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_3D, light_texture());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shader_interface->atlas);

    glClearColor(BLACK);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    for (size_t i = 0; i < GRID_AREA; ++i) {
        if (planes_bb_check(camera.frustum.planes, wrld.chunks[i].bounding_box)) {
            glUniform3fv(shader_interface->uniforms.chunk_offset, 1, wrld.chunks[i].chunk_pos.raw);
            glBindVertexArray(wrld.chunks[i].VAO);
            glDrawArrays(GL_TRIANGLES, 0, wrld.chunks[i].vertex_count);
        }
    }

    // The crosshair is an overlay: drawn last, never hidden by terrain.
    glDisable(GL_DEPTH_TEST);
    crosshair_draw();
}
