#ifndef GFX_H
#define GFX_H

// GL-side declarations, kept out of vixx.h so that probes never need them.
#include "vixx.h"

// A PNG from the app bundle's Resources folder (elsewhere, from beside the program) as RGBA; a failure exits. Free it with
// stbi_image_free.
extern unsigned char *picture_load(const char *name, int *w, int *h);
extern GLuint texture_create(const unsigned char *rgba, int w, int h); // nearest filtering
extern GLuint atlas_load(void);

// The held pass (model_gl.c): what is in hand, drawn over the finished frame.
typedef struct { GLuint vao, vbo; GLsizei vertices; } gpu_mesh;
extern void vertex_layout(void); // describes VERTEX_FLOATS vertices to the bound VAO, from the bound VBO
extern gpu_mesh gpu_mesh_upload(vx_mesh *mesh); // of VERTEX_FLOATS vertices, which are freed
extern void held_pass_begin(GLuint texture, vec3s tint); // clears the depth buffer, so that no wall cuts into what follows
extern void held_part_draw(gpu_mesh part, mat4s mvp, mat3s normals, float heat);
extern void held_pass_end(void);

// Centre of the atlas's opaque white texel, for drawing untextured shapes.
#define ATLAS_WHITE_UV ((vec2s){ 127.5f / ATLAS_W, 63.5f / ATLAS_H })

// Parts of the atlas for ui_sprite, as (u0, v0, u1, v1).
static inline vec4s atlas_tile_uv(int tile) {
    vec2s uv = atlas_tile_origin(tile);
    return (vec4s){ uv.x, uv.y, uv.x + ATLAS_TILE_U, uv.y + ATLAS_TILE_V };
}

extern void models_gl_init(GLuint atlas_texture); // builds the GPU buffers of the models that are drawn on their own: the machine, the room light and the held ones; after the atlas
extern void specters_gl_init(void); // builds the shroud's buffer
extern void specters_draw(float game_time); // at the end of draw(), inside the darkness pass
extern bool frustum_sees(vx_bounding_box bb); // whether any of the box is in view, as of draw's camera
extern void chunk_upload(vx_chunk *chunk); // sends chunk->mesh to the GPU and releases it
extern void chunk_rebuild_around(int x, int z); // re-mesh and upload every chunk a block change there affects

// The GPU copy of light.c's grids: red is warm light (placed lamps, the lantern, the lamp in hand), green the machine's.
extern void light_texture_init(void); // uploads everything; later calls reuse the texture
extern void light_texture_sync(void); // uploads what changed since the last upload
extern GLuint light_texture(void);

// The world is drawn offscreen between post_begin and post_end, then shown with the darkness effect.
extern void post_init(int px_w, int px_h);
extern void post_resize(int px_w, int px_h); // a size of zero is fine
extern void post_begin(void);
extern void post_end(float darkness); // 0 shows the world unchanged, 1 is the strongest

// 2D drawing in one batch: ui_begin, then rects, text and sprites in back-to-front order, then ui_end.
// Units are screen pixels from the top left, rounded to whole ones. Colours are 0-1, alpha not premultiplied.
extern void ui_init(GLuint atlas_texture);
extern void ui_begin(int px_w, int px_h);
extern void ui_rect(float x, float y, float w, float h, vec4s rgba);
extern void ui_text(float x, float y, float scale, const char *s, vec4s rgba); // 8 px cells times scale
extern float ui_text_width(const char *s, float scale);
// Only some rows of one character, 0 to FONT_CELL - 1 from the top. x and y are where all of it would start.
extern void ui_glyph_rows(float x, float y, float scale, char c, int from, int rows, vec4s rgba);
// Part of the atlas. The tint multiplies its colours, except emissive texels, and tint.a fades all of it.
extern void ui_sprite(float x, float y, float w, float h, vec4s uv, vec4s tint);
// The icons that gen_atlas.py draws in a strip, FONT_CELL font pixels wide and tall.
typedef enum { ICON_DRILL, ICON_BETTER_DRILL, ICON_BEST_DRILL, ICON_LANTERN, ICON_PACK, ICON_LAMP, ICON_LADDER, ICON_BEACON,
               ICON_BLADE, ICON_STAKE, ICON_AGATE, ICON_UNIT } ui_icon_name;
extern void ui_icon(float x, float y, float scale, ui_icon_name icon);
// Painted metal in the machine's manner: a lit upper edge, a shaded lower one. And a screw, 3 font pixels wide.
extern void ui_plate(int x, int y, int w, int h, int scale, vec4s paint);
extern void ui_screw(int x, int y, int scale, vec4s paint);
extern void ui_end(int crt); // draws the batch; non-zero darkens every third pixel row

extern void blade_gl_init(void); // loads sev_blade.png; a failure exits
extern void blade_draw(float dx, float dy, float swing, vec3s tint, int px_w, int px_h); // the arguments of blade_mvp

// What is in hand, after the darkness pass; go on with hud_draw, which belongs in front. heat, 0 to 1, makes a drill's
// emitter glow. beam_on draws the beam from it to the crosshair.
extern void held_model_draw(held_pose p, vec3s tint, float heat, bool beam_on, int px_w, int px_h);
extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h);
extern void screen_draw(const menu_state *m, const game_state *g, int px_w, int px_h); // the open menu
extern void screen_shut_draw(const menu_state *m, const game_state *g, int px_w, int px_h); // the machine's eyes, closing over the world

#endif // GFX_H
