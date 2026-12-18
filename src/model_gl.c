#include "gfx.h"

// The machine's model, on the GPU. It is built once, around the origin cell's centre, and moved there by chunk_offset.
static GLuint machine_vao, machine_vbo;
static GLsizei machine_vertices;

extern void models_gl_init(void) {
    vx_mesh mesh = {0};
    machine_vertices = model_emit(&mesh, MODEL_MACHINE, 0, 0, 0, 0);

    glGenVertexArrays(1, &machine_vao);
    glGenBuffers(1, &machine_vbo);
    glBindVertexArray(machine_vao);
    glBindBuffer(GL_ARRAY_BUFFER, machine_vbo);
    glBufferData(GL_ARRAY_BUFFER, mesh.count * sizeof(float), mesh.items, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(6 * sizeof(float)));
    da_free(mesh);
}

// The machine's cells are solid, so light never reaches them: with the light box on, the shader samples light as
// light_sample_point does, from the cell that a face inside the box looks out into.
extern void machine_draw(shader_interface *s) {
    const int *o = wrld.machine_origin;
    const vec3s at = { (float)o[0], (float)o[1], (float)o[2] };
    const vec3s lo = { at.x + MODEL_MACHINE_LO_X, at.y + MODEL_MACHINE_LO_Y, at.z + MODEL_MACHINE_LO_Z };
    const vec3s hi = { at.x + MODEL_MACHINE_HI_X, at.y + MODEL_MACHINE_HI_Y, at.z + MODEL_MACHINE_HI_Z };
    glUniform3fv(s->uniforms.chunk_offset, 1, at.raw);
    glUniform1i(s->uniforms.light_box_on, 1);
    glUniform3fv(s->uniforms.light_box_min, 1, lo.raw);
    glUniform3fv(s->uniforms.light_box_max, 1, hi.raw);
    glBindVertexArray(machine_vao);
    glDrawArrays(GL_TRIANGLES, 0, machine_vertices);
    glUniform1i(s->uniforms.light_box_on, 0);
}
