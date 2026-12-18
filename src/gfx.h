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

#define HELD_SPRITE_SIZE 32 // atlas pixels
#define HELD_SPRITE_TOP 96

// What is in hand: 0 shovel, 1 drill, 2 better drill, 3 lamp, 4 ladder, 5 beacon. The first four fill a row, so the ladder
// sits on its own among the tiles, at (64, 32), and the beacon at the start of the rows below, at (0, 128).
static inline vec4s atlas_held_uv(int index) {
    const int x = index == 4 ? 64 : index == 5 ? 0 : index * HELD_SPRITE_SIZE;
    const int y = index == 4 ? 32 : index == 5 ? 128 : HELD_SPRITE_TOP;
    const float w = (float)HELD_SPRITE_SIZE / ATLAS_W, h = (float)HELD_SPRITE_SIZE / ATLAS_H;
    const float u = (float)x / ATLAS_W, v = (float)y / ATLAS_H;
    return (vec4s){ u, v, u + w, v + h };
}

extern void models_gl_init(void); // builds the GPU buffers of the models that are drawn on their own: the machine; after the atlas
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

extern void held_draw(held_pose p, vec3s tint, int px_w, int px_h); // what is in hand; go on with hud_draw, which belongs in front
extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h);
extern void screen_draw(const menu_state *m, const game_state *g, int px_w, int px_h); // the open menu

#endif // GFX_H
