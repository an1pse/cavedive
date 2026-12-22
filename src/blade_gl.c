// The Severance Blade in the left hand: the owner's picture, extruded. Where it stands is blade_mvp in model.c.
#include "stb_image.h"
#include "gfx.h"

static gpu_mesh blade;
static GLuint picture;

extern void blade_gl_init(void) {
    int w, h;
    unsigned char *pixels = picture_load("sev_blade.png", &w, &h);
    picture = texture_create(pixels, w, h);
    vx_mesh mesh = {0};
    sprite_extrude(&mesh, pixels, w, h);
    blade = gpu_mesh_upload(&mesh);
    stbi_image_free(pixels);
}

extern void blade_draw(float dx, float dy, float swing, vec3s tint, int px_w, int px_h) {
    if (px_w < 1 || px_h < 1) return;
    // For the shading alone: the half turn of the pose, then y and z swapped, so that the face that looks at the player is the
    // one lit in full.
    const mat3s front_lit = { .raw = { { -1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } } };
    held_pass_begin(picture, tint);
    held_part_draw(blade, blade_mvp((float)px_w / px_h, dx, dy, swing), front_lit, 0);
    held_pass_end();
}
