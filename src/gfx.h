#ifndef GFX_H
#define GFX_H

// GL-side declarations, kept out of vixx.h so that probes never need them.
#include "vixx.h"

extern GLuint atlas_load(void);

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
#define FONT_CELL 8 // atlas pixels, and the width and height of a character at scale 1
extern void ui_init(GLuint atlas_texture);
extern void ui_begin(int px_w, int px_h);
extern void ui_rect(float x, float y, float w, float h, vec4s rgba);
extern void ui_text(float x, float y, float scale, const char *s, vec4s rgba); // 8 px cells times scale
extern float ui_text_width(const char *s, float scale);
// Part of the atlas. The tint multiplies its colours, except emissive texels, and tint.a fades all of it.
extern void ui_sprite(float x, float y, float w, float h, vec4s uv, vec4s tint);
extern void ui_end(int crt); // draws the batch; non-zero darkens every third pixel row

// What is in hand, after the darkness pass; go on with hud_draw, which belongs in front. heat, 0 to 1, makes a drill's bit glow.
extern void held_model_draw(held_pose p, vec3s tint, float heat, int px_w, int px_h);
extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h);
extern void screen_draw(const menu_state *m, const game_state *g, int px_w, int px_h); // the open menu

#endif // GFX_H
