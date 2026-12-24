#include "gfx.h"

// The held pass: the placement maths is held_mvp in model.c, which a probe checks. Nothing here depends on the window but its size.

#define BEAM_CORE 0.012f // half widths, in blocks
#define BEAM_GLOW 0.03f

static gpu_mesh machine, room_light;
static gpu_mesh held_body[MODEL_COUNT], held_emitter[MODEL_COUNT]; // the emitter is empty for all but the drills
static gpu_mesh beam; // a box of half width 1 around the way from the origin to (0, 0, -1)
static GLuint held_shader, atlas;
static GLint mvp_uniform, rotation_uniform, tint_uniform, heat_uniform;

extern void vertex_layout(void) {
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, VERTEX_FLOATS * sizeof(float), (void*)(6 * sizeof(float)));
}

// A model on the GPU: built once around its own origin.
extern gpu_mesh gpu_mesh_upload(vx_mesh *mesh) {
    gpu_mesh g = { .vertices = (GLsizei)(mesh->count / VERTEX_FLOATS) };
    glGenVertexArrays(1, &g.vao);
    glGenBuffers(1, &g.vbo);
    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, mesh->count * sizeof(float), mesh->items, GL_STATIC_DRAW);
    vertex_layout();
    da_free(*mesh);
    return g;
}

extern void models_gl_init(GLuint atlas_texture) {
    atlas = atlas_texture;
    vx_mesh mesh = {0};
    model_emit(&mesh, MODEL_MACHINE, 0, 0, 0, 0);
    machine = gpu_mesh_upload(&mesh);
    mesh = (vx_mesh){0};
    model_emit(&mesh, MODEL_ROOM_LIGHT, 0, 0, 0, 0);
    room_light = gpu_mesh_upload(&mesh);

    for (int m = MODEL_DRILL0; m < MODEL_COUNT; ++m) {
        mesh = (vx_mesh){0};
        model_emit_part(&mesh, (model_id)m, false);
        held_body[m] = gpu_mesh_upload(&mesh);
        mesh = (vx_mesh){0};
        if (model_emit_part(&mesh, (model_id)m, true)) held_emitter[m] = gpu_mesh_upload(&mesh);
        else da_free(mesh);
    }
    mesh = (vx_mesh){0};
    da_reserve(&mesh, 36 * VERTEX_FLOATS);
    const vec2s white = ATLAS_WHITE_UV;
    for (int face = 0; face < 6; ++face, mesh.count += 6 * VERTEX_FLOATS)
        box_face(mesh.items + mesh.count, face, (float[]){ -1, -1, -1 }, (float[]){ 1, 1, 0 }, white.x, white.y, white.x, white.y);
    beam = gpu_mesh_upload(&mesh);

    held_shader = held_shader_create();
    mvp_uniform = uniform_find(held_shader, "mvp");
    rotation_uniform = uniform_find(held_shader, "model_rotation");
    tint_uniform = uniform_find(held_shader, "tint");
    heat_uniform = uniform_find(held_shader, "heat");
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

extern void held_pass_begin(GLuint texture, vec3s tint) {
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glUseProgram(held_shader);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform3f(tint_uniform, fminf(tint.x, 1.0f), fminf(tint.y, 1.0f), fminf(tint.z, 1.0f));
}

extern void held_part_draw(gpu_mesh part, mat4s mvp, mat3s normals, float heat) {
    glUniformMatrix4fv(mvp_uniform, 1, GL_FALSE, mvp.raw[0]);
    glUniformMatrix3fv(rotation_uniform, 1, GL_FALSE, normals.raw[0]);
    glUniform1f(heat_uniform, heat);
    glBindVertexArray(part.vao);
    glDrawArrays(GL_TRIANGLES, 0, part.vertices);
}

extern void held_pass_end(void) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
}

// Its light is only painted: a core, and a glow added over it. Both at full heat, which takes nothing from the light around.
static void beam_draw(model_id m, float aspect, held_pose p) {
    held_part_draw(beam, held_beam_mvp(m, aspect, p.dx, p.dy, BEAM_CORE), glms_mat3_identity(), 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    held_part_draw(beam, held_beam_mvp(m, aspect, p.dx, p.dy, BEAM_GLOW), glms_mat3_identity(), 1);
    glDisable(GL_BLEND);
}

extern void held_model_draw(held_pose p, vec3s tint, float heat, bool beam_on, int px_w, int px_h) {
    if (px_w < 1 || px_h < 1) return;
    const model_id m = (model_id)(MODEL_DRILL0 + p.sprite);

    const mat4s mvp = held_mvp(m, (float)px_w / px_h, p.dx, p.dy);

    held_pass_begin(atlas, tint);
    held_part_draw(held_body[m], mvp, glms_mat3_identity(), 0);
    if (held_emitter[m].vertices) held_part_draw(held_emitter[m], mvp, glms_mat3_identity(), heat);
    if (beam_on) beam_draw(m, (float)px_w / px_h, p);
    held_pass_end();
}
