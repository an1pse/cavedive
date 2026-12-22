#include "gfx.h"

// The held pass: the placement maths is held_mvp in model.c, which a probe checks. Nothing here depends on the window but its size.

// A model on the GPU: built once around its own origin.
typedef struct { GLuint vao, vbo; GLsizei vertices; } gpu_mesh;

static gpu_mesh machine, room_light;
static gpu_mesh held_body[MODEL_COUNT], held_bit[MODEL_COUNT]; // the bit is empty for all but the drills
static GLuint held_shader, atlas;
static GLint mvp_uniform, rotation_uniform, tint_uniform, heat_uniform;

static gpu_mesh upload(vx_mesh *mesh) {
    gpu_mesh g = { .vertices = (GLsizei)(mesh->count / VERTEX_FLOATS) };
    glGenVertexArrays(1, &g.vao);
    glGenBuffers(1, &g.vbo);
    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, mesh->count * sizeof(float), mesh->items, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(6 * sizeof(float)));
    da_free(*mesh);
    return g;
}

extern void models_gl_init(GLuint atlas_texture) {
    atlas = atlas_texture;
    vx_mesh mesh = {0};
    model_emit(&mesh, MODEL_MACHINE, 0, 0, 0, 0);
    machine = upload(&mesh);
    mesh = (vx_mesh){0};
    model_emit(&mesh, MODEL_ROOM_LIGHT, 0, 0, 0, 0);
    room_light = upload(&mesh);

    for (int m = MODEL_DRILL0; m < MODEL_COUNT; ++m) {
        mesh = (vx_mesh){0};
        model_emit_bit(&mesh, (model_id)m, false);
        held_body[m] = upload(&mesh);
        mesh = (vx_mesh){0};
        if (model_emit_bit(&mesh, (model_id)m, true)) held_bit[m] = upload(&mesh);
        else da_free(mesh);
    }

    held_shader = held_shader_create();
    mvp_uniform = glGetUniformLocation(held_shader, "mvp");
    rotation_uniform = glGetUniformLocation(held_shader, "model_rotation");
    tint_uniform = glGetUniformLocation(held_shader, "tint");
    heat_uniform = glGetUniformLocation(held_shader, "heat");
}

// The machine's cells are solid, so light never reaches them: with the light box on, the shader samples light as
// light_sample_point does, from the cell that a face inside the box looks out into.
extern void machine_draw(shader_interface *s) {
    const int *o = wrld.machine_origin;
    const vec3s at = { (float)o[0], (float)o[1], (float)o[2] };
    const vec3s lo = { at.x - 0.5f, at.y - 0.5f, at.z - 0.5f }; // the outer bounds of the 27 solid cells
    const vec3s hi = { at.x + 2.5f, at.y + 2.5f, at.z + 2.5f };
    glUniform3fv(s->uniforms.chunk_offset, 1, at.raw);
    glUniform1i(s->uniforms.light_box_on, 1);
    glUniform3fv(s->uniforms.light_box_min, 1, lo.raw);
    glUniform3fv(s->uniforms.light_box_max, 1, hi.raw);
    glBindVertexArray(machine.vao);
    glDrawArrays(GL_TRIANGLES, 0, machine.vertices);
    glUniform1i(s->uniforms.light_box_on, 0);
}

// A fixture in each light's cell, unless something fills it.
extern void room_lights_draw(shader_interface *s) {
    glBindVertexArray(room_light.vao);
    for (int i = 0; i < ROOM_LIGHTS; ++i) {
        const int *c = wrld.room_lights[i];
        if (world_get_block(c[0], c[1], c[2]) != AIR) continue;
        glUniform3f(s->uniforms.chunk_offset, (float)c[0], (float)c[1], (float)c[2]);
        glDrawArrays(GL_TRIANGLES, 0, room_light.vertices);
    }
}

// Draws what is in hand over the finished frame. The depth buffer is cleared first, so that no wall cuts into the model.
extern void held_model_draw(held_pose p, vec3s tint, float heat, int px_w, int px_h) {
    if (px_w < 1 || px_h < 1) return;
    const model_id m = (model_id)(MODEL_DRILL0 + p.sprite);

    const mat4s mvp = held_mvp(m, (float)px_w / px_h, p.dx, p.dy);

    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glUseProgram(held_shader);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas);
    glUniform3f(tint_uniform, fminf(tint.x, 1.0f), fminf(tint.y, 1.0f), fminf(tint.z, 1.0f));

    glUniform1f(heat_uniform, 0);
    const mat3s still = glms_mat3_identity();
    glUniformMatrix4fv(mvp_uniform, 1, GL_FALSE, mvp.raw[0]);
    glUniformMatrix3fv(rotation_uniform, 1, GL_FALSE, still.raw[0]);
    glBindVertexArray(held_body[m].vao);
    glDrawArrays(GL_TRIANGLES, 0, held_body[m].vertices);

    if (held_bit[m].vertices) { // the bit turns about the drill's long axis, which is z through the origin
        const mat4s spin = glms_rotate(glms_mat4_identity(), to_radian(p.spin), (vec3s){ 0, 0, 1 });
        const mat4s spun = glms_mat4_mul(mvp, spin);
        const mat3s normals = glms_mat4_pick3(spin);
        glUniformMatrix4fv(mvp_uniform, 1, GL_FALSE, spun.raw[0]);
        glUniformMatrix3fv(rotation_uniform, 1, GL_FALSE, normals.raw[0]);
        glUniform1f(heat_uniform, heat);
        glBindVertexArray(held_bit[m].vao);
        glDrawArrays(GL_TRIANGLES, 0, held_bit[m].vertices);
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
}
