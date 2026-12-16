#ifndef GFX_H
#define GFX_H

// GL-side declarations, kept out of vixx.h so that probes never need them.
#include "vixx.h"

extern GLuint atlas_load(void);

// Centre of the atlas's opaque white texel, for drawing untextured shapes.
#define ATLAS_WHITE_UV ((vec2s){ 127.5f / ATLAS_SIZE, 63.5f / ATLAS_SIZE })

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

// 2D drawing in one batch: ui_begin, then rects and text in back-to-front order, then ui_end.
// Units are screen pixels from the top left, rounded to whole ones. Colours are 0-1, alpha not premultiplied.
extern void ui_init(GLuint atlas_texture);
extern void ui_begin(int px_w, int px_h);
extern void ui_rect(float x, float y, float w, float h, vec4s rgba);
extern void ui_text(float x, float y, float scale, const char *s, vec4s rgba); // 8 px cells times scale
extern float ui_text_width(const char *s, float scale);
extern void ui_end(int crt); // draws the batch; non-zero darkens every third pixel row

extern void hud_draw(const game_state *g, crosshair_state crosshair, int px_w, int px_h);
extern void screen_draw(const menu_state *m, const game_state *g, int px_w, int px_h); // the open menu

#endif // GFX_H
