// Draws the specters: each one's shroud, orbs and halos as instanced cubes and squares. All motion is the vertex shader's.
#include <math.h>
#include <stddef.h>
#include "gfx.h"

#define BOX_VERTICES 36
#define ORB_BOXES 3 // crossed, so that an orb looks round
// The furthest about the foot that the vertex shader can put anything: a cube bursting downward late in a death, which the
// hem's sway then throws back. Work them out again when its motion changes.
#define REACH_SIDE 4.2f
#define REACH_DOWN 1.3f
#define REACH_UP 3.9f

static GLuint shader, vao, vbo;
static GLsizei shroud_cubes;
static struct {
    GLint view, projection, foot, yaw, anger, burn, lunge, dying, time, flicker, mode, orbs, orb_centre;
} uniforms;

extern void specters_gl_init(void) {
    static shroud_cube cubes[SHROUD_MAX_CUBES];
    shroud_cubes = shroud_build(cubes, SHROUD_MAX_CUBES);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, shroud_cubes * sizeof *cubes, cubes, GL_STATIC_DRAW);
    // One record for each instance: (at, size), (edge, h, k, along), part. The orbs' passes ignore them.
    for (GLuint i = 0; i < 3; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof *cubes, (void*)offsetof(shroud_cube, at));
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof *cubes, (void*)offsetof(shroud_cube, edge));
    glVertexAttribPointer(2, 1, GL_UNSIGNED_BYTE, GL_FALSE, sizeof *cubes, (void*)offsetof(shroud_cube, part));

    shader = specter_shader_create();
#define FIND(name) uniforms.name = glGetUniformLocation(shader, #name)
    FIND(view); FIND(projection); FIND(foot); FIND(yaw); FIND(anger); FIND(burn); FIND(lunge); FIND(dying);
    FIND(time); FIND(flicker); FIND(mode); FIND(orbs); FIND(orb_centre);
#undef FIND
}

static bool in_view(const specter *s) {
    vec3s p = s->position;
    return frustum_sees((vx_bounding_box){ { p.x - REACH_SIDE, p.y - REACH_DOWN, p.z - REACH_SIDE },
                                           { p.x + REACH_SIDE, p.y + REACH_UP, p.z + REACH_SIDE } });
}

// How far through its death, 0..1.
static float dissolved(const specter *s) {
    if (s->mood != SPECTER_DYING) return 0;
    return fminf(s->dying / (s->burn >= BURN_TIME ? BURNT_SHOWN : DYING_SHOWN), 1.0f);
}

// The uniforms of one specter, its orbs among them.
static void set_specter(const specter *s, float game_time) {
    shroud_orb orbs[SHROUD_ORBS];
    shroud_orbs(game_time, s->anger, s->seed, orbs);
    float gone = dissolved(s), packed[SHROUD_ORBS][4];
    vec3s mean = {0};
    for (int i = 0; i < SHROUD_ORBS; ++i) {
        mean = glms_vec3_add(mean, glms_vec3_scale(orbs[i].at, 1.0f / SHROUD_ORBS));
        bool out = gone * (SHROUD_ORBS + 1) > i * 5 % SHROUD_ORBS + 1; // one by one, here and there
        *(vec3s*)packed[i] = orbs[i].at;
        packed[i][3] = out ? 0.0f : orbs[i].radius;
    }
    glUniform4fv(uniforms.orbs, SHROUD_ORBS, packed[0]);
    glUniform3fv(uniforms.orb_centre, 1, mean.raw);
    glUniform3fv(uniforms.foot, 1, s->position.raw);
    glUniform1f(uniforms.yaw, to_radian(s->yaw));
    glUniform1f(uniforms.anger, s->anger);
    glUniform1f(uniforms.burn, s->burn / BURN_TIME);
    glUniform1f(uniforms.lunge, s->lunge);
    glUniform1f(uniforms.dying, gone);
    glUniform1f(uniforms.time, game_time + s->seed * 1.7f); // each moves to its own beat
}

// Needs the light texture on unit 1, as draw leaves it.
extern void specters_draw(float game_time) {
    if (!specters.count) return;
    glUseProgram(shader);
    glUniformMatrix4fv(uniforms.view, 1, GL_FALSE, (const GLfloat *)&camera.transforms.view);
    glUniformMatrix4fv(uniforms.projection, 1, GL_FALSE, (const GLfloat *)&camera.transforms.projection);
    glUniform1f(uniforms.flicker, light_flicker(game_time));
    glBindVertexArray(vao);

    for (size_t i = 0; i < specters.count; ++i) {
        const specter *s = &specters.items[i];
        if (!in_view(s)) continue;
        set_specter(s, game_time);
        glUniform1i(uniforms.mode, 0);
        glDrawArraysInstanced(GL_TRIANGLES, 0, BOX_VERTICES, shroud_cubes);
        glUniform1i(uniforms.mode, 1);
        glDrawArraysInstanced(GL_TRIANGLES, 0, BOX_VERTICES, SHROUD_ORBS * ORB_BOXES);
    }

    // The halos, over every body: added, and hidden by depth but writing none.
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    for (size_t i = 0; i < specters.count; ++i) {
        const specter *s = &specters.items[i];
        if (!in_view(s)) continue;
        set_specter(s, game_time);
        glUniform1i(uniforms.mode, 2);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, SHROUD_ORBS);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}
