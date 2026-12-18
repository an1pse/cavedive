#include <string.h>
#include "vixx.h"
#include "models_data.h"

// Keeps interpolated UVs off the region's edge, as the mesher does for tiles.
#define TEXEL_INSET (1.0f / 32)

#define MODEL_FROM(boxes_, name) { boxes_, (int)(sizeof boxes_ / sizeof *boxes_), \
    { MODEL_##name##_LO_X, MODEL_##name##_LO_Y, MODEL_##name##_LO_Z }, { MODEL_##name##_HI_X, MODEL_##name##_HI_Y, MODEL_##name##_HI_Z } }

const model_def MODELS[MODEL_COUNT] = {
    [MODEL_LAMP] = MODEL_FROM(lamp_boxes, LAMP),
    [MODEL_CACHE] = MODEL_FROM(cache_boxes, CACHE),
    [MODEL_BEACON] = MODEL_FROM(beacon_boxes, BEACON),
    [MODEL_MACHINE] = MODEL_FROM(machine_boxes, MACHINE),
    [MODEL_DRILL0] = MODEL_FROM(drill0_boxes, DRILL0),
    [MODEL_DRILL1] = MODEL_FROM(drill1_boxes, DRILL1),
    [MODEL_DRILL2] = MODEL_FROM(drill2_boxes, DRILL2),
    [MODEL_HELD_LAMP] = MODEL_FROM(held_lamp_boxes, HELD_LAMP),
    [MODEL_HELD_LADDER] = MODEL_FROM(held_ladder_boxes, HELD_LADDER),
    [MODEL_HELD_BEACON] = MODEL_FROM(held_beacon_boxes, HELD_BEACON),
};

// part: -1 for every box, 1 for those of the bit, 0 for the others.
static int emit_boxes(vx_mesh *mesh, model_id m, int gem_colour, float x, float y, float z, int part) {
    const model_def *def = &MODELS[m];
    const float gem_shift = (gem_colour < 0 ? 0 : gem_colour) * (float)MODEL_GEM_STRIDE / ATLAS_W;
    da_reserve(mesh, mesh->count + (size_t)def->count * 36 * VERTEX_FLOATS);
    const float origin[3] = { x, y, z };
    int added = 0;

    for (int i = 0; i < def->count; ++i) {
        const model_box *box = &def->boxes[i];
        if (part >= 0 && (box->part == PART_BIT) != (part == 1)) continue;
        for (int face = 0; face < 6; ++face) {
            const int *n = cube_faces[face].normal, *r = cube_faces[face].right, *u = cube_faces[face].up;
            const uint16_t *uv = box->uv[face];
            const float shift = box->part == PART_GEM ? gem_shift : 0;
            const float u0 = (float)uv[0] / ATLAS_W + TEXEL_INSET / ATLAS_W + shift, u1 = (float)uv[2] / ATLAS_W - TEXEL_INSET / ATLAS_W + shift;
            const float v0 = (float)uv[1] / ATLAS_H + TEXEL_INSET / ATLAS_H, v1 = (float)uv[3] / ATLAS_H - TEXEL_INSET / ATLAS_H;
            float *out = mesh->items + mesh->count;
            for (int k = 0; k < 6; ++k, out += VERTEX_FLOATS) {
                const int s = face_corners[k][0], t = face_corners[k][1];
                for (int a = 0; a < 3; ++a) {
                    out[a] = origin[a] + (n[a] + s * r[a] + t * u[a] > 0 ? box->hi[a] : box->lo[a]);
                    out[3 + a] = (float)n[a];
                }
                out[6] = s > 0 ? u1 : u0;
                out[7] = t > 0 ? v0 : v1;
            }
            mesh->count += 6 * VERTEX_FLOATS;
            added += 6;
        }
    }
    return added;
}

int model_emit(vx_mesh *mesh, model_id m, int gem_colour, float x, float y, float z) {
    return emit_boxes(mesh, m, gem_colour, x, y, z, -1);
}

int model_emit_bit(vx_mesh *mesh, model_id m, bool bit) {
    return emit_boxes(mesh, m, 0, 0, 0, 0, bit ? 1 : 0);
}

vec3s light_sample_point(vec3s p, vec3s n, bool use_box, vec3s box_lo, vec3s box_hi) {
    if (!use_box) return p;
    const float eps = 1e-4f;
    if (p.x < box_lo.x - eps || p.x > box_hi.x + eps || p.y < box_lo.y - eps || p.y > box_hi.y + eps ||
        p.z < box_lo.z - eps || p.z > box_hi.z + eps) return p;

    const float pv[3] = { p.x, p.y, p.z }, nv[3] = { n.x, n.y, n.z }, lo[3] = { box_lo.x, box_lo.y, box_lo.z }, hi[3] = { box_hi.x, box_hi.y, box_hi.z };
    float t = INFINITY; // the distance to the first face that n leaves the box through
    int out = -1;
    for (int a = 0; a < 3; ++a) {
        if (nv[a] == 0) continue;
        const float d = ((nv[a] > 0 ? hi[a] : lo[a]) - pv[a]) / nv[a];
        if (d < t) { t = d; out = a; }
    }
    if (t == INFINITY) return p;
    // The bottom and the back border rock, so a face that would leave there is lit from the front instead.
    if (nv[out] < 0 && out != 0) return (vec3s){ p.x, p.y, box_hi.z };
    return (vec3s){ p.x + n.x * t, p.y + n.y * t, p.z + n.z * t };
}

// The held pass. The model is seen through its own projection with a fixed vertical field of view, turned to point away and to
// the left as in the owner's sketches. Its place on the window is set after the projection, in NDC, so that it doesn't depend on
// the window's shape: the receiver's back is a fixed distance, in half heights, in from the right edge, and the picture, scaled about
// the lower right corner, never grows wider than at the reference aspect. Wide windows keep the model's height, narrow ones its width.
#define HELD_FOV 60.0f // degrees, vertical
#define HELD_NEAR 0.05f
#define HELD_FAR 10.0f
#define HELD_X 0.46f // blocks from the eye: right, down, and away along -z, as at the reference aspect
#define HELD_Y -0.32f
#define HELD_Z -1.0f
#define HELD_YAW 49.0f // degrees about y, then about x: the model points down -z, so this turns its end to the left and up
#define HELD_PITCH 12.0f
#define HELD_REF_ASPECT (16.0f / 9)
#define HELD_OFFSET_NDC 0.03f // a pose's dx or dy, in half screen heights per unit. The 40 units of a switch's drop take the
                              // model's highest point, which can lie 2.5 blocks away, below the screen.

mat4s held_mvp(float aspect, float dx, float dy) {
    const mat4s projection = glms_perspective(to_radian(HELD_FOV), aspect, HELD_NEAR, HELD_FAR);
    mat4s model = glms_translate(glms_mat4_identity(), (vec3s){ HELD_X, HELD_Y, HELD_Z });
    model = glms_rotate(model, to_radian(HELD_PITCH), (vec3s){ 1, 0, 0 });
    model = glms_rotate(model, to_radian(HELD_YAW), (vec3s){ 0, 1, 0 });
    // The model's x is right at the reference aspect, which is where the shift is 0, and from there the shift keeps the back of the
    // receiver the same distance in from the right edge. Translations act on clip coordinates, where they add t * w: a constant shift on the screen.
    const mat4s move = glms_translate(glms_mat4_identity(), (vec3s){ 1 - HELD_REF_ASPECT / aspect + dx * HELD_OFFSET_NDC / aspect, -dy * HELD_OFFSET_NDC, 0 });
    const float k = fminf(1.0f, aspect / HELD_REF_ASPECT);
    mat4s corner = glms_translate(glms_mat4_identity(), (vec3s){ 1, -1, 0 });
    corner = glms_scale(corner, (vec3s){ k, k, 1 });
    corner = glms_translate(corner, (vec3s){ -1, 1, 0 });
    return glms_mat4_mul(corner, glms_mat4_mul(move, glms_mat4_mul(projection, model)));
}
