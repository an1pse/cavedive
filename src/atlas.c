#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#include <SDL3/SDL_filesystem.h>
#include <stdio.h>
#include <stdlib.h>
#include "gfx.h"

// Loads atlas.png from the app bundle's Resources folder (elsewhere, from beside the program).
// The game can't draw without it, so any failure exits.
extern GLuint atlas_load(void) {
    const char *base = SDL_GetBasePath();
    char path[4096];
    snprintf(path, sizeof path, "%satlas.png", base ? base : "");

    int w, h;
    stbi_uc *pixels = stbi_load(path, &w, &h, NULL, 4);
    if (!pixels) {
        fprintf(stderr, "Couldn't load the texture atlas %s: %s\n", path, stbi_failure_reason());
        exit(EXIT_FAILURE);
    }
    if (w != ATLAS_SIZE || h != ATLAS_SIZE) {
        fprintf(stderr, "The texture atlas %s is %dx%d, expected %dx%d\n", path, w, h, ATLAS_SIZE, ATLAS_SIZE);
        exit(EXIT_FAILURE);
    }

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    stbi_image_free(pixels);
    return texture;
}
