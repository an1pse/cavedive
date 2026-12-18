#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "vixx.h"

// The value of a macro as text, to build shader source from the constants that C code shares.
#define TEXT(value) #value
#define VALUE(macro) TEXT(macro)

static const char *voxel_vertex_source =
"#version 410 core\n"
"layout (location = 0) in vec3 vertex_pos;\n"
"layout (location = 1) in vec3 voxel_normal;\n"
"layout (location = 2) in vec2 atlas_uv;\n"
"out vec3 frag_pos;\n"
"out vec3 normal;\n"
"out vec2 uv;\n"
"uniform mat4 view;\n"
"uniform mat4 projection;\n"
"uniform vec3 chunk_offset;\n"

"void main()\n"
"{\n"
"   frag_pos = vertex_pos + chunk_offset;\n"
"   gl_Position = projection * view * vec4(frag_pos, 1.0f);\n"
"   normal = voxel_normal;\n"
"   uv = atlas_uv;\n"
"}\n";

static const char *voxel_fragment_source =
"#version 410 core\n"
"out vec4 frag_color;\n"

"in vec3 frag_pos;\n"
"in vec3 normal;\n"
"in vec2 uv;\n"
"uniform sampler2D atlas;\n"
"uniform sampler3D light_tex;\n" // levels 0-15 as 0-1: red is warm, green the machine
"uniform float flicker;\n"
// The machine's cells are solid and hold no light, so faces inside its box take the light of the cell they look out into.
// light_sample_point (model.c) does the same.
"uniform int light_box_on;\n"
"uniform vec3 light_box_min;\n"
"uniform vec3 light_box_max;\n"

// From vixx.h. light_tint_at (light.c) does the same maths as brightness(), warm_light() and the sum in main().
"const float WARM_STRENGTH = " VALUE(WARM_STRENGTH) ";\n"
"const vec3 GREEN_LIGHT = vec3(" VALUE(GREEN_LIGHT_R) ", " VALUE(GREEN_LIGHT_G) ", " VALUE(GREEN_LIGHT_B) ");\n"
"const vec3 AMBIENT = vec3(" VALUE(AMBIENT_R) ", " VALUE(AMBIENT_G) ", " VALUE(AMBIENT_B) ");\n"
"const float FALLOFF = " VALUE(FALLOFF) ";\n"

// Brightness of a light level: 0 at level 0, 1 at level 15.
"float brightness(float level) {\n"
"   float darkest = pow(FALLOFF, 15.0f);\n"
"   return max((pow(FALLOFF, 15.0f - level) - darkest) / (1.0f - darkest), 0.0f);\n"
"}\n"

// From deep orange when dim to pale warm white when bright.
"vec3 warm_light(float b) {\n"
"   return vec3(1.0f, " VALUE(WARM_GREEN_DIM) " + " VALUE(WARM_GREEN_RISE) " * b * b, "
                     VALUE(WARM_BLUE_DIM) " + " VALUE(WARM_BLUE_RISE) " * b * b) * b * WARM_STRENGTH;\n"
"}\n"

// Where light is sampled for the point p on a face looking along n.
"vec3 sample_point(vec3 p, vec3 n) {\n"
"   const float eps = 0.0001f;\n"
"   if (light_box_on == 0 || any(lessThan(p, light_box_min - eps)) || any(greaterThan(p, light_box_max + eps))) return p;\n"
"   float t = 1.0e30f;\n" // the distance to the first face that n leaves the box through
"   int side = -1;\n"
"   for (int a = 0; a < 3; ++a) {\n"
"       if (n[a] == 0.0f) continue;\n"
"       float d = ((n[a] > 0.0f ? light_box_max[a] : light_box_min[a]) - p[a]) / n[a];\n"
"       if (d < t) { t = d; side = a; }\n"
"   }\n"
"   if (t == 1.0e30f) return p;\n"
// The bottom and the back border rock, so a face that would leave there is lit from the front instead.
"   if (n[side] < 0.0f && side != 0) return vec3(p.x, p.y, light_box_max.z);\n"
"   return p + n * t;\n"
"}\n"

"void main() {\n"
"   vec4 texel = texture(atlas, uv);\n"
// The gaps of a ladder. Nearest filtering never mixes their 0 with the alpha beside them.
"   if (texel.a == 0.0f) discard;\n"
// Emissive texels have alpha 200 in the atlas, all others 255.
"   if (texel.a < 0.9f) {\n"
"       frag_color = vec4(texel.rgb, 1.0f);\n"
"       return;\n"
"   }\n"
// Sampled level with the centre of the cell the face looks into: the next block for a full
// face, the block's own cell for a face inside it, like a lamp's or a ladder's front. Along the face, filtering blends in the
// blocks beside it, and solid ones hold 0, which darkens corners softly.
"   vec3 at = sample_point(frag_pos, normal);\n"
"   vec3 cell = mix(at, floor(at + normal * 0.01f + 0.5f), abs(normal));\n"
"   vec2 level = texture(light_tex, (cell + 0.5f) / vec3(textureSize(light_tex, 0))).rg * 15.0f;\n"
"   vec3 light = warm_light(brightness(level.r) * flicker) + GREEN_LIGHT * brightness(level.g) + AMBIENT;\n"
"   frag_color = vec4(texel.rgb * light, 1.0f);\n"
"}\n";

// The held models: lit by a fixed factor for each way a face looks, and by the tint of the light at the eye.
static const char *held_vertex_source =
"#version 410 core\n"
"layout (location = 0) in vec3 vertex_pos;\n"
"layout (location = 1) in vec3 model_normal;\n"
"layout (location = 2) in vec2 atlas_uv;\n"
"out vec3 normal;\n"
"out vec2 uv;\n"
"uniform mat4 mvp;\n"
"uniform mat3 model_rotation;\n" // turns the normals with a part that spins, so that its shading stays where the light is

"void main() {\n"
"   gl_Position = mvp * vec4(vertex_pos, 1.0f);\n"
"   normal = model_rotation * model_normal;\n"
"   uv = atlas_uv;\n"
"}\n";

static const char *held_fragment_source =
"#version 410 core\n"
"out vec4 frag_color;\n"

"in vec3 normal;\n"
"in vec2 uv;\n"
"uniform sampler2D atlas;\n"
"uniform vec3 tint;\n"

"const float FACE_UP = 1.0f, FACE_DOWN = 0.45f, FACE_RIGHT = 0.8f, FACE_LEFT = 0.7f, FACE_END = 0.6f;\n"

"void main() {\n"
"   vec4 texel = texture(atlas, uv);\n"
"   if (texel.a == 0.0f) discard;\n"
// Emissive texels have alpha 200 in the atlas, all others 255.
"   if (texel.a < 0.9f) {\n"
"       frag_color = vec4(texel.rgb, 1.0f);\n"
"       return;\n"
"   }\n"
// The squares of the normal's parts weigh the factors of the axes: exact on a face that looks along one, smooth on a turning one.
"   vec3 w = normal * normal;\n"
"   float face = w.x * (normal.x > 0.0f ? FACE_RIGHT : FACE_LEFT) + w.y * (normal.y > 0.0f ? FACE_UP : FACE_DOWN) + w.z * FACE_END;\n"
"   frag_color = vec4(texel.rgb * face * tint, 1.0f);\n"
"}\n";

static const char *ui_vertex_source =
"#version 410 core\n"
"layout (location = 0) in vec2 pixel;\n" // origin at the top left, y down
"layout (location = 1) in vec2 atlas_uv;\n"
"layout (location = 2) in vec4 vertex_color;\n"
"out vec2 uv;\n"
"out vec4 color;\n"
"uniform vec2 screen_size;\n"

"void main() {\n"
"   vec2 p = pixel / screen_size * 2.0f - 1.0f;\n"
"   gl_Position = vec4(p.x, -p.y, 0.0f, 1.0f);\n"
"   uv = atlas_uv;\n"
"   color = vertex_color;\n"
"}\n";

static const char *ui_fragment_source =
"#version 410 core\n"
"out vec4 frag_color;\n"

"in vec2 uv;\n"
"in vec4 color;\n"
"uniform sampler2D atlas;\n"
"uniform bool crt;\n"

"const float SCANLINE = 0.6f;\n" // brightness of every third pixel row on the CRT screen

"void main() {\n"
"   vec4 texel = texture(atlas, uv);\n"
"   frag_color = color * texel;\n"
// Emissive texels have alpha 200/255, and no glyph or rect does. They keep their own colour, and only the tint's alpha fades them.
// The test relies on the atlas being sampled with nearest filtering: linear would blend edge alphas into the range.
"   if (texel.a > 0.5f && texel.a < 0.9f) frag_color = vec4(texel.rgb, color.a);\n"
"   if (crt && int(gl_FragCoord.y) % 3 == 0) frag_color.rgb *= SCANLINE;\n"
"}\n";

// One triangle that covers the screen, without vertex data.
static const char *post_vertex_source =
"#version 410 core\n"
"void main() {\n"
"   gl_Position = vec4(gl_VertexID == 1 ? 3.0f : -1.0f, gl_VertexID == 2 ? 3.0f : -1.0f, 0.0f, 1.0f);\n"
"}\n";

static const char *post_fragment_source =
"#version 410 core\n"
"out vec4 frag_color;\n"

"uniform sampler2D scene;\n"
"uniform float darkness;\n" // 0-1; every step below changes nothing at 0

"const vec3 LUMA = vec3(0.2126f, 0.7152f, 0.0722f);\n"
"const float GREY = 0.75f;\n"
"const float DIM = 0.55f;\n"
"const vec3 COLD = vec3(0.85f, 0.95f, 1.15f);\n"
// Where the vignette starts and is black, as distance from the centre: 0 there, 1 in the corners.
"const vec2 VIGNETTE_WEAK = vec2(0.55f, 1.0f);\n"
"const vec2 VIGNETTE_FULL = vec2(0.18f, 0.72f);\n"

"void main() {\n"
"   vec3 rgb = texelFetch(scene, ivec2(gl_FragCoord.xy), 0).rgb;\n"
"   rgb = mix(rgb, vec3(dot(rgb, LUMA)), GREY * darkness);\n"
"   rgb *= mix(1.0f, DIM, darkness);\n"
"   rgb *= mix(vec3(1.0f), COLD, darkness);\n"
"   float distance = length(gl_FragCoord.xy / vec2(textureSize(scene, 0)) - 0.5f) * sqrt(2.0f);\n"
"   vec2 edges = mix(VIGNETTE_WEAK, VIGNETTE_FULL, darkness);\n"
"   rgb *= 1.0f - darkness * smoothstep(edges.x, edges.y, distance);\n"
"   frag_color = vec4(rgb, 1.0f);\n"
"}\n";

static GLuint shader_stage_compile(GLenum stage, const char *source) {
    GLuint shader = glCreateShader(stage);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[1024];
        glGetShaderInfoLog(shader, sizeof(log), NULL, log);
        fprintf(stderr, "%s SHADER COMPILATION ERROR:\n%s\n",
                stage == GL_VERTEX_SHADER ? "VERTEX" : "FRAGMENT", log);
        exit(EXIT_FAILURE);
    }
    return shader;
}

static GLuint shader_program_compile(const char *vertex_source, const char *fragment_source) {
    GLuint vertex_shader   = shader_stage_compile(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment_shader = shader_stage_compile(GL_FRAGMENT_SHADER, fragment_source);

    GLuint program = glCreateProgram();
    glAttachShader(program, vertex_shader);
    glAttachShader(program, fragment_shader);
    glLinkProgram(program);

    GLint success;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char log[1024];
        glGetProgramInfoLog(program, sizeof(log), NULL, log);
        fprintf(stderr, "SHADER PROGRAM LINKING ERROR:\n%s\n", log);
        exit(EXIT_FAILURE);
    }

    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);
    return program;
}

extern void voxel_shader_create(shader_interface *shader_interface) {
    shader_interface->shader = shader_program_compile(voxel_vertex_source, voxel_fragment_source);

    glUseProgram(shader_interface->shader);
    shader_interface->uniforms.view = glGetUniformLocation(shader_interface->shader, "view");
    assert(shader_interface->uniforms.view > -1);
    shader_interface->uniforms.projection = glGetUniformLocation(shader_interface->shader, "projection");
    assert(shader_interface->uniforms.projection > -1);
    shader_interface->uniforms.chunk_offset = glGetUniformLocation(shader_interface->shader, "chunk_offset");
    assert(shader_interface->uniforms.chunk_offset > -1);
    shader_interface->uniforms.flicker = glGetUniformLocation(shader_interface->shader, "flicker");
    assert(shader_interface->uniforms.flicker > -1);

    shader_interface->uniforms.light_box_on = glGetUniformLocation(shader_interface->shader, "light_box_on");
    assert(shader_interface->uniforms.light_box_on > -1);
    shader_interface->uniforms.light_box_min = glGetUniformLocation(shader_interface->shader, "light_box_min");
    assert(shader_interface->uniforms.light_box_min > -1);
    shader_interface->uniforms.light_box_max = glGetUniformLocation(shader_interface->shader, "light_box_max");
    assert(shader_interface->uniforms.light_box_max > -1);

    GLint atlas = glGetUniformLocation(shader_interface->shader, "atlas");
    assert(atlas > -1);
    glUniform1i(atlas, 0);
    GLint light_tex = glGetUniformLocation(shader_interface->shader, "light_tex");
    assert(light_tex > -1);
    glUniform1i(light_tex, 1);
}

extern GLuint held_shader_create(void) {
    GLuint shader = shader_program_compile(held_vertex_source, held_fragment_source);

    glUseProgram(shader);
    GLint atlas = glGetUniformLocation(shader, "atlas");
    assert(atlas > -1);
    glUniform1i(atlas, 0);
    return shader;
}

extern GLuint ui_shader_create(void) {
    GLuint shader = shader_program_compile(ui_vertex_source, ui_fragment_source);

    glUseProgram(shader);
    GLint atlas = glGetUniformLocation(shader, "atlas");
    assert(atlas > -1);
    glUniform1i(atlas, 0);
    return shader;
}

extern GLuint post_shader_create(void) {
    GLuint shader = shader_program_compile(post_vertex_source, post_fragment_source);

    glUseProgram(shader);
    GLint scene = glGetUniformLocation(shader, "scene");
    assert(scene > -1);
    glUniform1i(scene, 0);
    return shader;
}
