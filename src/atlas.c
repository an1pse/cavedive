#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#include <SDL3/SDL_filesystem.h>
#include <stdio.h>
#include <stdlib.h>
#include "gfx.h"

extern unsigned char *picture_load(const char *name, int *w, int *h) {
    const char *base = SDL_GetBasePath();
    char path[4096];
    snprintf(path, sizeof path, "%s%s", base ? base : "", name);

    stbi_uc *pixels = stbi_load(path, w, h, NULL, 4);
    if (!pixels) {
        fprintf(stderr, "Couldn't load the picture %s: %s\n", path, stbi_failure_reason());
        exit(EXIT_FAILURE);
    }
    return pixels;
}

extern GLuint texture_create(const unsigned char *rgba, int w, int h) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return texture;
}

// The game can't draw without the atlas, so any failure exits.
extern GLuint atlas_load(void) {
    int w, h;
    unsigned char *pixels = picture_load("atlas.png", &w, &h);
    if (w != ATLAS_W || h != ATLAS_H) {
        fprintf(stderr, "The texture atlas atlas.png is %dx%d, expected %dx%d\n", w, h, ATLAS_W, ATLAS_H);
        exit(EXIT_FAILURE);
    }
    GLuint texture = texture_create(pixels, w, h);
    stbi_image_free(pixels);
    return texture;
}
