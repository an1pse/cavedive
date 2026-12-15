#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "winrend.h"

static const char *voxel_vertex_source =
"#version 410 core\n"
"layout (location = 0) in vec3 vertex_pos;\n"
"layout (location = 1) in vec3 voxel_normal;\n"
"layout (location = 2) in vec2 atlas_uv;\n"
"out vec3 frag_pos;\n"
"out vec3 normal;\n"
"out vec3 player_light;\n"
"out vec2 uv;\n"
"uniform mat4 view;\n"
"uniform mat4 projection;\n"
"uniform vec3 cam_pos;\n"
"uniform vec3 chunk_offset;\n"

"void main()\n"
"{\n"
"   frag_pos = vertex_pos + chunk_offset;\n"
"   gl_Position = projection * view * vec4(frag_pos, 1.0f);\n"
"   normal = voxel_normal;\n"
"   player_light = cam_pos;\n"
"   uv = atlas_uv;\n"
"}\n";

static const char *voxel_fragment_source =
"#version 410 core\n"
"out vec4 frag_color;\n"

"in vec3 frag_pos;\n"
"in vec3 normal;\n"
"in vec3 player_light;\n"
"in vec2 uv;\n"
"uniform sampler2D atlas;\n"

"void main() {\n"
"   vec4 texel = texture(atlas, uv);\n"
// Emissive texels have alpha 200 in the atlas, all others 255.
"   if (texel.a < 0.9f) {\n"
"       frag_color = vec4(texel.rgb, 1.0f);\n"
"       return;\n"
"   }\n"
"   vec3 light = vec3(1.0f, 1.0f, 1.0f);\n"
"   vec3 light_pos = player_light;\n"
// ambient
"   float ambient_strength = 0.5f;\n"
"   vec3 ambient = light * ambient_strength;\n"
// diffuse
"   vec3 norm = normalize(normal);\n"
"   vec3 light_dir = normalize(light_pos - frag_pos);\n"
"   float diff = max(dot(norm, light_dir), 0.0);\n"
"   vec3 diffuse = diff * light;\n"
// attenuation
"   float light_constant = 1.0f;\n"
"   float light_linear = 0.014f;\n"
"   float light_quadratic = 0.0007f;\n"

"   float distance = length(light_pos - frag_pos);\n"
"   float attenuation = 1.0f / (light_constant + light_linear * distance + light_quadratic * (distance * distance));\n"
"   ambient *= attenuation;\n"
"   diffuse *= attenuation;\n"
"   vec3 result = (ambient + diffuse) * texel.rgb;\n"
"   frag_color = vec4(result, 1.0f);\n"
"}\n";

static const char *crosshair_vertex_source =
"#version 410 core\n"
"layout (location = 0) in vec2 line;\n"

"void main() {\n"
"   gl_Position = vec4(line, 0.0f, 1.0f);\n"
"}\n";

static const char *crosshair_fragment_source =
"#version 410 core\n"
"out vec4 frag_color;\n"

"void main() {\n"
"   frag_color = vec4(1.0f, 1.0f, 1.0f, 1.0f);\n"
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
    shader_interface->uniforms.cam_pos = glGetUniformLocation(shader_interface->shader, "cam_pos");
    assert(shader_interface->uniforms.cam_pos > -1);
    shader_interface->uniforms.chunk_offset = glGetUniformLocation(shader_interface->shader, "chunk_offset");
    assert(shader_interface->uniforms.chunk_offset > -1);

    GLint atlas = glGetUniformLocation(shader_interface->shader, "atlas");
    assert(atlas > -1);
    glUniform1i(atlas, 0);
}

extern GLuint crosshair_shader_create(void) {
    return shader_program_compile(crosshair_vertex_source, crosshair_fragment_source);
}
