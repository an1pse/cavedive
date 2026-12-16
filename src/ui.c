#include <math.h>
#include <stddef.h>
#include <string.h>
#include "gfx.h"

// The atlas's font, in pixels: ASCII 32-95 in square cells.
#define FONT_TOP 64
#define FONT_CELL 8
#define FONT_CELLS_PER_ROW 16

typedef struct {
    float x, y, u, v;
    vec4s color;
} ui_vertex;

static struct {
    ui_vertex *items;
    size_t count;
    size_t capacity;
} batch; // keeps its memory between frames

static GLuint atlas, shader, vao, vbo;
static GLint screen_size_uniform, crt_uniform;
static int screen_w, screen_h;

extern void ui_init(GLuint atlas_texture) {
    atlas = atlas_texture;
    shader = ui_shader_create();
    screen_size_uniform = glGetUniformLocation(shader, "screen_size");
    crt_uniform = glGetUniformLocation(shader, "crt");

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(ui_vertex), (void*)offsetof(ui_vertex, x));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ui_vertex), (void*)offsetof(ui_vertex, u));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(ui_vertex), (void*)offsetof(ui_vertex, color));
}

extern void ui_begin(int px_w, int px_h) {
    screen_w = px_w;
    screen_h = px_h;
    batch.count = 0;
}

// Edges land on whole pixels, so that glyphs stay crisp wherever the caller puts them.
static void quad(float x, float y, float w, float h, vec2s uv_min, vec2s uv_max, vec4s color) {
    float x0 = floorf(x + 0.5f), x1 = floorf(x + w + 0.5f);
    float y0 = floorf(y + 0.5f), y1 = floorf(y + h + 0.5f);
    ui_vertex a = { x0, y0, uv_min.x, uv_min.y, color }, b = { x1, y0, uv_max.x, uv_min.y, color };
    ui_vertex c = { x1, y1, uv_max.x, uv_max.y, color }, d = { x0, y1, uv_min.x, uv_max.y, color };
    da_append(&batch, a);
    da_append(&batch, b);
    da_append(&batch, c);
    da_append(&batch, a);
    da_append(&batch, c);
    da_append(&batch, d);
}

extern void ui_rect(float x, float y, float w, float h, vec4s rgba) {
    quad(x, y, w, h, ATLAS_WHITE_UV, ATLAS_WHITE_UV, rgba);
}

extern void ui_sprite(float x, float y, float w, float h, vec4s uv, vec4s tint) {
    quad(x, y, w, h, (vec2s){ uv.x, uv.y }, (vec2s){ uv.z, uv.w }, tint);
}

extern void ui_text(float x, float y, float scale, const char *s, vec4s rgba) {
    const float size = FONT_CELL * scale;
    for (; *s; ++s, x += size) {
        int c = *s >= 'a' && *s <= 'z' ? *s - 'a' + 'A' : *s;
        if (c <= ' ' || c > '_') continue; // a space, or not in the font
        int cell = c - ' ';
        vec2s uv = { (float)(cell % FONT_CELLS_PER_ROW * FONT_CELL) / ATLAS_SIZE,
                     (float)(FONT_TOP + cell / FONT_CELLS_PER_ROW * FONT_CELL) / ATLAS_SIZE };
        vec2s uv_end = { uv.x + (float)FONT_CELL / ATLAS_SIZE, uv.y + (float)FONT_CELL / ATLAS_SIZE };
        quad(x, y, size, size, uv, uv_end, rgba);
    }
}

extern float ui_text_width(const char *s, float scale) {
    return strlen(s) * FONT_CELL * scale;
}

extern void ui_end(int crt) {
    glUseProgram(shader);
    glUniform2f(screen_size_uniform, screen_w, screen_h);
    glUniform1i(crt_uniform, crt != 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, batch.count * sizeof(ui_vertex), batch.items, GL_STREAM_DRAW);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)batch.count);

    // The world needs blending off; draw() turns depth testing and culling on itself.
    glDisable(GL_BLEND);
}
