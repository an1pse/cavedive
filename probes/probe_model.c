#include "probe.h"

static void check_emit(void) {
    vx_mesh mesh = {0};
    int n = model_emit(&mesh, MODEL_LAMP, -1, 3, 4, 5);
    CHECK_INT(n, MODELS[MODEL_LAMP].count * 36);
    CHECK_INT((long long)(mesh.count / VERTEX_FLOATS), n);
    for (int i = 0; i < n; ++i) {
        const float *v = mesh.items + i * VERTEX_FLOATS;
        CHECK(v[0] >= 3 + MODELS[MODEL_LAMP].lo[0] - 1e-5f && v[0] <= 3 + MODELS[MODEL_LAMP].hi[0] + 1e-5f);
        CHECK(v[1] >= 4 - 0.5f - 1e-5f);
    }
}

static void check_bounds(void) {
    CHECK_NEAR(MODELS[MODEL_LAMP].lo[1], -0.5f, 1e-6);   // stands on the floor
    CHECK_NEAR(MODELS[MODEL_CACHE].lo[1], -0.5f, 1e-6);
    CHECK_NEAR(MODELS[MODEL_BEACON].lo[1], -0.5f, 1e-6);
    CHECK_NEAR(MODELS[MODEL_ROOM_LIGHT].hi[1], 0.5f, 1e-6); // flush with the ceiling
    // The machine fits its cube, every axis, and faces +z.
    for (int a = 0; a < 3; ++a) {
        CHECK(MODELS[MODEL_MACHINE].lo[a] >= -0.5f - 1e-6);
        CHECK(MODELS[MODEL_MACHINE].hi[a] <= 2.5f + 1e-6);
    }
    // Every box lies in its model's bounds, and every uv region lies in the atlas.
    for (int m = 0; m < MODEL_COUNT; ++m) {
        const model_def *d = &MODELS[m];
        if (!d->boxes) continue;
        for (int i = 0; i < d->count; ++i) {
            for (int a = 0; a < 3; ++a) {
                CHECK(d->boxes[i].lo[a] >= d->lo[a] - 1e-6f && d->boxes[i].hi[a] <= d->hi[a] + 1e-6f);
                CHECK(d->boxes[i].lo[a] < d->boxes[i].hi[a]);
            }
            for (int f = 0; f < 6; ++f) {
                const uint16_t *uv = d->boxes[i].uv[f];
                CHECK(uv[0] < uv[2] && uv[1] < uv[3] && uv[2] <= ATLAS_W && uv[3] <= ATLAS_H);
            }
        }
    }
}

static void check_gems(void) {
    // Gem colour shifts only gem faces' u.
    vx_mesh a = {0}, b = {0}, c = {0};
    model_emit(&a, MODEL_BEACON, 0, 0, 0, 0);
    model_emit(&b, MODEL_BEACON, 3, 0, 0, 0);
    model_emit(&c, MODEL_BEACON, -1, 0, 0, 0);
    int shifted = 0;
    for (int i = 0; i < (int)(a.count / VERTEX_FLOATS); ++i) {
        float du = b.items[i * VERTEX_FLOATS + 6] - a.items[i * VERTEX_FLOATS + 6];
        if (fabsf(du) > 1e-6f) { CHECK_NEAR(du, 3.0f * MODEL_GEM_STRIDE / ATLAS_W, 1e-6); ++shifted; }
        CHECK_NEAR(c.items[i * VERTEX_FLOATS + 6], a.items[i * VERTEX_FLOATS + 6], 1e-9);
    }
    CHECK(shifted > 0);
}

// The six held models: each exists, points down -z, keeps its art off the blocks and the font, and only the drills have a bit.
static void check_held(void) {
    int bits[MODEL_COUNT] = {0};
    for (int m = MODEL_DRILL0; m < MODEL_COUNT; ++m) {
        const model_def *d = &MODELS[m];
        CHECK(d->boxes != NULL && d->count > 0);
        CHECK(d->lo[2] < -0.4f && d->hi[2] < 0.25f); // the body's back is at the origin, the model reaches away from it
        int bit_boxes = 0;
        for (int i = 0; i < d->count; ++i) {
            bit_boxes += d->boxes[i].part == PART_BIT;
            for (int f = 0; f < 6; ++f) {
                const uint16_t *uv = d->boxes[i].uv[f];
                CHECK(!(uv[0] < 128 && uv[1] < 96)); // tiles 0 to 31, the white texel and the font are not for models
            }
        }
        bits[m] = bit_boxes;
        vx_mesh all = {0}, body = {0}, bit = {0};
        const int n_all = model_emit(&all, (model_id)m, 0, 0, 0, 0);
        const int n_body = model_emit_bit(&body, (model_id)m, false), n_bit = model_emit_bit(&bit, (model_id)m, true);
        CHECK_INT(n_all, d->count * 36); // every box has all 6 faces
        CHECK_INT(n_bit, bit_boxes * 36);
        CHECK_INT(n_body + n_bit, n_all);
    }
    for (int m = MODEL_DRILL0; m <= MODEL_DRILL2; ++m) CHECK(bits[m] > 0);
    CHECK(MODELS[MODEL_DRILL0].count < MODELS[MODEL_DRILL1].count && MODELS[MODEL_DRILL1].count < MODELS[MODEL_DRILL2].count);
    CHECK(MODELS[MODEL_DRILL0].lo[2] > MODELS[MODEL_DRILL1].lo[2] && MODELS[MODEL_DRILL1].lo[2] > MODELS[MODEL_DRILL2].lo[2]); // longer each tier
    CHECK_INT(bits[MODEL_HELD_LAMP] + bits[MODEL_HELD_LADDER] + bits[MODEL_HELD_BEACON], 0);
}

// Whatever the window's shape, every held model at rest points at the crosshair from the lower right and stops short of it. The
// bottom of the screen cuts off a drill's back, which may reach behind the eye, the other items stay on the screen from 16:9 up,
// and a switch's drop takes all of it below.
static vec4s held_point(mat4s mvp, float x, float y, float z) {
    const vec4s v = glms_mat4_mulv(mvp, (vec4s){ x, y, z, 1 });
    return (vec4s){ v.x / v.w, v.y / v.w, v.z / v.w, v.w }; // w is the distance ahead of the eye
}

static void check_held_placement(void) {
    const float aspects[] = { 0.5f, 0.75f, 1.0f, 1.78f, 2.4f, 3.5f, 6.0f };
    for (size_t i = 0; i < sizeof aspects / sizeof *aspects; ++i)
        for (int m = MODEL_DRILL0; m < MODEL_COUNT; ++m) {
            const model_def *d = &MODELS[m];
            const bool drill = m <= MODEL_DRILL2;
            for (int drop = 0; drop < 2; ++drop) {
                const mat4s mvp = held_mvp((model_id)m, aspects[i], 0, drop ? 41.5f : 0);
                float right = -1e9f, far_right = -1e9f, top = -1e9f; // far_right: of the end away from the player
                for (int c = 0; c < 4; ++c)
                    for (int step = 0; step <= 64; ++step) { // along the box's four long edges, as far as they are ahead of the eye
                        const vec4s v = held_point(mvp, c & 1 ? d->hi[0] : d->lo[0], c & 2 ? d->hi[1] : d->lo[1], d->lo[2] + (d->hi[2] - d->lo[2]) * step / 64);
                        if (!drill || step == 0) CHECK(v.w > 0.05f);
                        if (v.w <= 0.05f) continue; // the near plane
                        right = fmaxf(right, v.x); top = fmaxf(top, v.y);
                        if (step == 0) far_right = fmaxf(far_right, v.x);
                        if (v.w < 0.1f) CHECK(v.y < -1); // off the screen by the near plane, or the player would look into the cut body
                    }
                if (drop) { CHECK(top < -1); continue; }
                CHECK(top < 0.3f); // the lower half, give or take the bit
                const vec4s aim = held_point(mvp, 0, 0, -held_aim_dist((model_id)m)), tip = held_point(mvp, 0, 0, d->lo[2]);
                CHECK_NEAR(aim.x, 0, 1e-4);
                CHECK_NEAR(aim.y, 0, 1e-4);
                CHECK(tip.x * aspects[i] > 0.02f && tip.x < 0.6f && tip.y < -0.02f && tip.y > -0.6f); // x in half heights, like y
                if (!drill) CHECK(right > 0.2f && far_right <= 1 && (aspects[i] < 1.7f || right <= 1)); // a narrow window may cut off the near end
            }
        }
}

static void check_sprite(void) {
    vx_mesh m = {0};
    const uint8_t two[2 * 1 * 4] = { 255,0,0,255,  0,255,0,255 };
    CHECK_INT(sprite_extrude(&m, two, 2, 1), 10 * 6); // two cubes, less the two faces between them
    CHECK_INT((long long)(m.count / VERTEX_FLOATS), 10 * 6);
    for (int i = 0; i < 10 * 6; ++i) { // centred across, one unit tall, one pixel thick, and each cube has its pixel's colour
        const float *v = m.items + i * VERTEX_FLOATS;
        CHECK(v[0] >= -1 && v[0] <= 1 && v[1] >= 0 && v[1] <= 1 && fabsf(fabsf(v[2]) - 0.5f) < 1e-6f);
        CHECK(fabsf(v[6] - 0.25f) < 1e-6f || fabsf(v[6] - 0.75f) < 1e-6f);
        CHECK_NEAR(v[7], 0.5f, 1e-6);
    }
    const uint8_t hole[2 * 1 * 4] = { 255,0,0,255,  0,255,0,127 };
    m.count = 0;
    CHECK_INT(sprite_extrude(&m, hole, 2, 1), 6 * 6);
}

// Whatever the window's shape, the blade at rest stands in the lower left with its grip cut off; its swing goes towards the
// middle and comes back.
static void check_blade(void) {
    const float aspects[] = { 4.0f / 3, 16.0f / 9, 21.0f / 9 };
    for (size_t i = 0; i < sizeof aspects / sizeof *aspects; ++i) {
        const mat4s rest = blade_mvp(aspects[i], 0, 0, 0);
        const vec4s tip = held_point(rest, BLADE_TIP.x, BLADE_TIP.y, 0), end = held_point(rest, BLADE_END.x, BLADE_END.y, 0);
        CHECK(tip.w > 0.05f && end.w > 0.05f);
        CHECK(tip.x > -1 && tip.x < -0.3f && tip.y > -0.3f && tip.y < 0.4f);
        CHECK(end.x < -0.3f && end.y < -1.05f); // still cut off at the top of the bob
        CHECK(fabsf(tip.x - end.x) * aspects[i] < 0.15f); // upright; x in half heights, like y
        const vec4s mid = held_point(blade_mvp(aspects[i], 0, 0, 0.5f), BLADE_TIP.x, BLADE_TIP.y, 0);
        CHECK(mid.w > 0.05f && fabsf(mid.x) < fabsf(tip.x) - 0.2f);
        const mat4s done = blade_mvp(aspects[i], 0, 0, 1);
        for (int c = 0; c < 16; ++c) CHECK_NEAR(((const float *)done.raw)[c], ((const float *)rest.raw)[c], 1e-5);
    }
}

static void check_sample_point(void) {
    vec3s lo = { 254.5f, 44.5f, 249.5f }, hi = { 257.5f, 47.5f, 252.5f };
    vec3s q = light_sample_point((vec3s){ 256, 46, 251.9f }, (vec3s){ 0, 0, 1 }, true, lo, hi);
    CHECK_NEAR(q.z, 252.5f, 1e-5);
    CHECK_NEAR(q.x, 256, 1e-6);
    q = light_sample_point((vec3s){ 255.2f, 47.0f, 251 }, (vec3s){ 0, 1, 0 }, true, lo, hi);
    CHECK_NEAR(q.y, 47.5f, 1e-5);
    q = light_sample_point((vec3s){ 260, 46, 253 }, (vec3s){ 1, 0, 0 }, true, lo, hi);   // outside: unchanged
    CHECK_NEAR(q.x, 260, 1e-6);
    q = light_sample_point((vec3s){ 256, 46, 251.9f }, (vec3s){ 0, 0, 1 }, false, lo, hi);
    CHECK_NEAR(q.z, 251.9f, 1e-6);
    q = light_sample_point((vec3s){ 256, 46, 251.9f }, (vec3s){ 0, 0, -1 }, true, lo, hi);   // looks toward -z
    CHECK_NEAR(q.z, 252.5f, 1e-5);   // the back borders rock: out the front instead
    q = light_sample_point((vec3s){ 256, 46.375f, 252.1f }, (vec3s){ 0, -1, 0 }, true, lo, hi);   // a downward face
    CHECK_NEAR(q.z, 252.5f, 1e-5);
    CHECK_NEAR(q.y, 46.375f, 1e-6);
    CHECK_NEAR(q.x, 256, 1e-6);
    q = light_sample_point((vec3s){ 255, 46, 251 }, (vec3s){ -1, 0, 0 }, true, lo, hi);   // sides still exit along n
    CHECK_NEAR(q.x, 254.5f, 1e-5);
    CHECK_NEAR(q.z, 251, 1e-6);
}

int main(void) {
    check_emit();
    check_bounds();
    check_gems();
    check_held();
    check_held_placement();
    check_sample_point();
    check_sprite();
    check_blade();
    PROBE_END();
}
