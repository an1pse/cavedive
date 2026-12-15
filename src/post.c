#include <stdio.h>
#include <stdlib.h>
#include "gfx.h"

static GLuint framebuffer, color, depth, shader, vao;
static GLint darkness_uniform;

extern void post_init(int px_w, int px_h) {
    shader = post_shader_create();
    darkness_uniform = glGetUniformLocation(shader, "darkness");
    glGenVertexArrays(1, &vao); // empty: the core profile draws nothing without one

    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenRenderbuffers(1, &depth);
    glGenFramebuffers(1, &framebuffer);
    post_resize(px_w, px_h);
}

// Gives the same texture and renderbuffer new storage; GL frees the old one.
extern void post_resize(int px_w, int px_h) {
    // A minimised window can have no pixels, but a framebuffer needs at least one.
    if (px_w < 1) px_w = 1;
    if (px_h < 1) px_h = 1;

    while (glGetError() != GL_NO_ERROR) {} // so that the check below sees only errors from here
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, px_w, px_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, px_w, px_h);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    // Storage that can't be allocated leaves the old one attached, so the status alone isn't enough.
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER), error = glGetError();
    if (status != GL_FRAMEBUFFER_COMPLETE || error != GL_NO_ERROR) {
        fprintf(stderr, "POST FRAMEBUFFER ERROR: can't create it at %dx%d (status 0x%04x, error 0x%04x)\n",
                px_w, px_h, status, error);
        exit(EXIT_FAILURE);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

extern void post_begin(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}

extern void post_end(float darkness) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(shader);
    glUniform1f(darkness_uniform, darkness);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
