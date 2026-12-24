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
    [MODEL_ROOM_LIGHT] = MODEL_FROM(room_light_boxes, ROOM_LIGHT),
    [MODEL_DRILL0] = MODEL_FROM(drill0_boxes, DRILL0),
    [MODEL_DRILL1] = MODEL_FROM(drill1_boxes, DRILL1),
    [MODEL_DRILL2] = MODEL_FROM(drill2_boxes, DRILL2),
    [MODEL_HELD_LAMP] = MODEL_FROM(held_lamp_boxes, HELD_LAMP),
    [MODEL_HELD_LADDER] = MODEL_FROM(held_ladder_boxes, HELD_LADDER),
    [MODEL_HELD_BEACON] = MODEL_FROM(held_beacon_boxes, HELD_BEACON),
};

extern void box_face(float *out, int face, const float lo[3], const float hi[3], float u0, float v0, float u1, float v1) {
    const int *n = cube_faces[face].normal, *r = cube_faces[face].right, *u = cube_faces[face].up;
    for (int i = 0; i < 6; ++i, out += VERTEX_FLOATS) {
        const int s = face_corners[i][0], t = face_corners[i][1];
        for (int a = 0; a < 3; ++a) {
            out[a] = n[a] + s * r[a] + t * u[a] > 0 ? hi[a] : lo[a];
            out[3 + a] = (float)n[a];
        }
        out[6] = s > 0 ? u1 : u0;
        out[7] = t > 0 ? v0 : v1;
    }
}

// part: -1 for every box, 1 for those of the emitter, 0 for the others.
static int emit_boxes(vx_mesh *mesh, model_id m, int gem_colour, float x, float y, float z, int part) {
    const model_def *def = &MODELS[m];
    const float gem_shift = (gem_colour < 0 ? 0 : gem_colour) * (float)MODEL_GEM_STRIDE / ATLAS_W;
    da_reserve(mesh, mesh->count + (size_t)def->count * 36 * VERTEX_FLOATS);
    int added = 0;

    for (int i = 0; i < def->count; ++i) {
        const model_box *box = &def->boxes[i];
        if (part >= 0 && (box->part == PART_EMITTER) != (part == 1)) continue;
        const float lo[3] = { x + box->lo[0], y + box->lo[1], z + box->lo[2] };
        const float hi[3] = { x + box->hi[0], y + box->hi[1], z + box->hi[2] };
        for (int face = 0; face < 6; ++face) {
            const uint16_t *uv = box->uv[face];
            const float shift = box->part == PART_GEM ? gem_shift : 0;
            const float u0 = (float)uv[0] / ATLAS_W + TEXEL_INSET / ATLAS_W + shift, u1 = (float)uv[2] / ATLAS_W - TEXEL_INSET / ATLAS_W + shift;
            const float v0 = (float)uv[1] / ATLAS_H + TEXEL_INSET / ATLAS_H, v1 = (float)uv[3] / ATLAS_H - TEXEL_INSET / ATLAS_H;
            box_face(mesh->items + mesh->count, face, lo, hi, u0, v0, u1, v1);
            mesh->count += 6 * VERTEX_FLOATS;
            added += 6;
        }
    }
    return added;
}

int model_emit(vx_mesh *mesh, model_id m, int gem_colour, float x, float y, float z) {
    return emit_boxes(mesh, m, gem_colour, x, y, z, -1);
}

int model_emit_part(vx_mesh *mesh, model_id m, bool emitter) {
    return emit_boxes(mesh, m, 0, 0, 0, 0, emitter ? 1 : 0);
}

int sprite_extrude(vx_mesh *mesh, const uint8_t *rgba, int w, int h) {
    const float px = 1.0f / h;
    int added = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (rgba[(y * w + x) * 4 + 3] < 128) continue;
            const float lo[3] = { (x - w * 0.5f) * px, (h - 1 - y) * px, -0.5f * px };
            const float hi[3] = { lo[0] + px, lo[1] + px, lo[2] + px };
            const float u = (x + 0.5f) / w, v = (y + 0.5f) / h; // every corner samples the pixel's centre
            for (int face = 0; face < 6; ++face) {
                const int *n = cube_faces[face].normal;
                const int nx = x + n[0], ny = y - n[1]; // the picture's rows go down
                if (!n[2] && nx >= 0 && nx < w && ny >= 0 && ny < h && rgba[(ny * w + nx) * 4 + 3] >= 128) continue;
                da_reserve(mesh, mesh->count + 6 * VERTEX_FLOATS);
                box_face(mesh->items + mesh->count, face, lo, hi, u, v, u, v);
                mesh->count += 6 * VERTEX_FLOATS;
                added += 6;
            }
        }
    return added;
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

// The held pass. The model is seen through its own projection, anchored at its origin and turned so that its axis meets the
// crosshair's ray held_aim_dist ahead: on the screen the tip points at the crosshair, and stops short of it. A drill is held close,
// low and to the right, so that the corner of the screen cuts off its back. The other items are held further out, to be seen whole.
// The anchor is as far in from the right edge, in half heights, as at the reference aspect. In narrower windows it keeps its share
// of the width instead, and past HELD_MAX_ASPECT its distance from the middle, or the model would turn side-on.
#define HELD_FOV 60.0f // degrees, vertical
#define HELD_NEAR 0.05f
#define HELD_FAR 10.0f
#define HELD_REF_ASPECT (16.0f / 9)
#define HELD_MAX_ASPECT 2.4f
#define HELD_DRILL_AIM 3.0f // a drill's aim distance over its length: nearer 1 shows more of its side, with the tip nearer the crosshair
#define HELD_ITEM_AIM 2.6f  // blocks
#define HELD_OFFSET_NDC 0.03f // a pose's dx or dy, in half screen heights per unit. The 40 units of a switch's drop take the
                              // model's highest point below the screen.
// The anchors, in blocks from the eye at the reference aspect: right, down, and away along -z.
static const vec3s HELD_DRILL_AT = { .x = 0.45f, .y = -0.55f, .z = -0.05f };
static const vec3s HELD_ITEM_AT = { .x = 0.62f, .y = -0.32f, .z = -1.0f };

static bool is_drill(model_id m) { return m >= MODEL_DRILL0 && m <= MODEL_DRILL2; }

float held_aim_dist(model_id m) { return is_drill(m) ? HELD_DRILL_AIM * -MODELS[m].lo[2] : HELD_ITEM_AIM; }

// An anchor of the reference aspect, moved for this one, on whichever side it is.
static vec3s held_anchor(vec3s anchor, float aspect) {
    const float half_height = -anchor.z * tanf(to_radian(HELD_FOV) / 2); // of the view, at the anchor's depth
    if (aspect < HELD_REF_ASPECT) anchor.x *= aspect / HELD_REF_ASPECT;
    else anchor.x += copysignf((fminf(aspect, HELD_MAX_ASPECT) - HELD_REF_ASPECT) * half_height, anchor.x);
    return anchor;
}

static mat4s held_project(mat4s model, float aspect, float dx, float dy) {
    const mat4s projection = glms_perspective(to_radian(HELD_FOV), aspect, HELD_NEAR, HELD_FAR);
    // Translations act on clip coordinates, where they add t * w: a constant shift on the screen.
    const mat4s move = glms_translate(glms_mat4_identity(), (vec3s){ dx * HELD_OFFSET_NDC / aspect, -dy * HELD_OFFSET_NDC, 0 });
    return glms_mat4_mul(move, glms_mat4_mul(projection, model));
}

mat4s held_mvp(model_id m, float aspect, float dx, float dy) {
    const vec3s anchor = held_anchor(is_drill(m) ? HELD_DRILL_AT : HELD_ITEM_AT, aspect);
    // The point on the crosshair's ray (the view's -z axis) at the aim distance from the anchor, and the turn that points -z at it.
    const float dist = held_aim_dist(m), side2 = anchor.x * anchor.x + anchor.y * anchor.y;
    const float yaw = asinf(anchor.x / dist), pitch = atan2f(-anchor.y, sqrtf(dist * dist - side2)); // about y, then about x
    mat4s model = glms_translate(glms_mat4_identity(), anchor);
    model = glms_rotate(model, pitch, (vec3s){ 1, 0, 0 });
    model = glms_rotate(model, yaw, (vec3s){ 0, 1, 0 });
    return held_project(model, aspect, dx, dy);
}

mat4s held_beam_mvp(model_id m, float aspect, float dx, float dy, float half_width) {
    const mat4s mvp = held_mvp(m, aspect, dx, dy);
    const vec4s aim = glms_mat4_mulv(held_mvp(m, aspect, 0, 0), (vec4s){ 0, 0, -held_aim_dist(m), 1 }); // where the pose doesn't reach
    const vec4s end = glms_mat4_mulv(glms_mat4_inv(mvp), aim);
    mat4s along = glms_translate(glms_mat4_identity(), (vec3s){ 0, 0, MODELS[m].lo[2] });
    along.col[2] = (vec4s){ -end.x, -end.y, MODELS[m].lo[2] - end.z, 0 };
    return glms_mat4_mul(mvp, glms_scale(along, (vec3s){ half_width, half_width, 1 }));
}

// The blade stands upright in the lower left, mirrored from the picture so that its edge faces the middle, its grip cut off by
// the screen's bottom edge. It is anchored at its grip's end and turns about that: the hand, which stays below the screen. A
// swing carries the tip towards the crosshair and away, and is short enough to stay off the right hand. The anchor is as far
// left as clears the HUD's bottom row at its widest in the default 1366x768 window. In 16:10 and 4:3 windows, and at larger
// HUD scales, it covers the last counts of a full row: the owner prefers that to a blade near the middle.
#define BLADE_SIZE 0.5f     // blocks: a side of the picture, so some 1.4 times that from grip to tip
#define BLADE_TURN (-45.0f) // degrees in the screen's plane, anticlockwise: stands the picture's diagonal up
#define BLADE_YAW (-20.0f)  // shows the thickness of the pixels
static const vec3s BLADE_AT = { .x = -0.48f, .y = -0.68f, .z = -1.0f };
// At the middle of a swing, on top of the rest pose.
#define SWING_ROLL (-15.0f)
#define SWING_PITCH (-35.0f)

mat4s blade_mvp(float aspect, float dx, float dy, float swing) {
    const float s = sinf(PI * swing); // out and back
    mat4s model = glms_translate(glms_mat4_identity(), held_anchor(BLADE_AT, aspect));
    model = glms_rotate(model, to_radian(SWING_ROLL) * s, (vec3s){ 0, 0, 1 });
    model = glms_rotate(model, to_radian(SWING_PITCH) * s, (vec3s){ 1, 0, 0 });
    model = glms_rotate(model, to_radian(BLADE_YAW), (vec3s){ 0, 1, 0 });
    model = glms_scale(model, (vec3s){ BLADE_SIZE, BLADE_SIZE, BLADE_SIZE });
    model = glms_rotate(model, PI, (vec3s){ 0, 1, 0 }); // half round, which mirrors the flat picture and keeps its winding
    model = glms_rotate(model, to_radian(BLADE_TURN), (vec3s){ 0, 0, 1 });
    model = glms_translate(model, glms_vec3_scale(BLADE_END, -1));
    return held_project(model, aspect, dx, dy);
}
