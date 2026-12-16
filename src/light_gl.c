#include "gfx.h"

#define LEVEL_TO_BYTE 17 // 15 * 17 = 255

static GLuint texture;

// Copies an inclusive box of cells from the light grids into the texture.
static void upload_box(const int lo[3], const int hi[3]) {
    int size[3];
    for (int i = 0; i < 3; ++i) size[i] = hi[i] - lo[i] + 1;

    arena_mark mark = scratch_begin();
    uint8_t *texels = arena_alloc(&scratch, (size_t)size[0] * size[1] * size[2], 2), *t = texels;
    for (int z = lo[2]; z <= hi[2]; ++z)
        for (int y = lo[1]; y <= hi[1]; ++y)
            for (int x = lo[0]; x <= hi[0]; ++x) {
                uint8_t fixed = light_get(LIGHT_FIXED, x, y, z), carried = light_get(LIGHT_PLAYER, x, y, z);
                *t++ = (fixed > carried ? fixed : carried) * LEVEL_TO_BYTE;
                *t++ = light_get(LIGHT_GREEN, x, y, z) * LEVEL_TO_BYTE;
            }

    GLint alignment;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // rows are packed, and an odd width isn't a multiple of 4 bytes
    glBindTexture(GL_TEXTURE_3D, texture);
    glTexSubImage3D(GL_TEXTURE_3D, 0, lo[0], lo[1], lo[2], size[0], size[1], size[2],
            GL_RG, GL_UNSIGNED_BYTE, texels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    scratch_end(mark);
}

extern void light_texture_init(void) {
    if (!texture) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_3D, texture);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RG8, WORLD_BLOCKS, CHUNK_SIZE, WORLD_BLOCKS, 0,
                GL_RG, GL_UNSIGNED_BYTE, NULL);
    }
    int lo[3], hi[3];
    light_take_dirty(lo, hi); // the whole grid goes up now, so nothing stays pending
    upload_box((int[3]){ 0, 0, 0 }, (int[3]){ WORLD_BLOCKS - 1, CHUNK_SIZE - 1, WORLD_BLOCKS - 1 });
}

extern void light_texture_sync(void) {
    int lo[3], hi[3];
    if (light_take_dirty(lo, hi)) upload_box(lo, hi);
}

extern GLuint light_texture(void) { return texture; }
