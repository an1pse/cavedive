#ifndef GFX_H
#define GFX_H

// GL-side declarations, kept out of vixx.h so that probes never need them.
#include "vixx.h"

extern GLuint atlas_load(void);

// The GPU copy of light.c's grids: red is warm light (placed and carried lamps), green the machine's.
extern void light_texture_init(void); // uploads everything; later calls reuse the texture
extern void light_texture_sync(void); // uploads what changed since the last upload
extern GLuint light_texture(void);

#endif // GFX_H
