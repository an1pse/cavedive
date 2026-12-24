#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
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

// The six held models: each exists, points down -z, keeps its art off the blocks and the font, and only the drills have an emitter.
static void check_held(void) {
    int emitters[MODEL_COUNT] = {0};
    for (int m = MODEL_DRILL0; m < MODEL_COUNT; ++m) {
        const model_def *d = &MODELS[m];
        CHECK(d->boxes != NULL && d->count > 0);
        CHECK(d->lo[2] < -0.4f && d->hi[2] < 0.25f); // the body's back is at the origin, the model reaches away from it
        int emitter_boxes = 0;
        for (int i = 0; i < d->count; ++i) {
            emitter_boxes += d->boxes[i].part == PART_EMITTER;
            for (int f = 0; f < 6; ++f) {
                const uint16_t *uv = d->boxes[i].uv[f];
                CHECK(!(uv[0] < 128 && uv[1] < 96)); // tiles 0 to 31, the white texel and the font are not for models
            }
        }
        emitters[m] = emitter_boxes;
        vx_mesh all = {0}, body = {0}, emitter = {0};
        const int n_all = model_emit(&all, (model_id)m, 0, 0, 0, 0);
        const int n_body = model_emit_part(&body, (model_id)m, false), n_emitter = model_emit_part(&emitter, (model_id)m, true);
        CHECK_INT(n_all, d->count * 36); // every box has all 6 faces
        CHECK_INT(n_emitter, emitter_boxes * 36);
        CHECK_INT(n_body + n_emitter, n_all);
    }
    const float lo[3] = { -0.171875f, -0.35f, -1.078125f }, hi[3] = { 0.15625f, 0.203125f, 0 }; // small at every tier
    for (int m = MODEL_DRILL0; m <= MODEL_DRILL2; ++m) {
        CHECK(emitters[m] > 0);
        for (int a = 0; a < 3; ++a) {
            CHECK_NEAR(MODELS[m].lo[a], lo[a], 1e-6);
            CHECK_NEAR(MODELS[m].hi[a], hi[a], 1e-6);
        }
    }
    CHECK(MODELS[MODEL_DRILL0].count < MODELS[MODEL_DRILL1].count && MODELS[MODEL_DRILL1].count < MODELS[MODEL_DRILL2].count);
    CHECK_INT(emitters[MODEL_HELD_LAMP] + emitters[MODEL_HELD_LADDER] + emitters[MODEL_HELD_BEACON], 0);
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
                CHECK(top < 0.3f); // the lower half, give or take the tip
                const vec4s aim = held_point(mvp, 0, 0, -held_aim_dist((model_id)m)), tip = held_point(mvp, 0, 0, d->lo[2]);
                CHECK_NEAR(aim.x, 0, 1e-4);
                CHECK_NEAR(aim.y, 0, 1e-4);
                CHECK(tip.x * aspects[i] > 0.02f && tip.x < 0.6f && tip.y < -0.02f && tip.y > -0.6f); // x in half heights, like y
                if (!drill) CHECK(right > 0.2f && far_right <= 1 && (aspects[i] < 1.7f || right <= 1)); // a narrow window may cut off the near end
            }
        }
}

// However the walk or a switch moves the drill, its beam starts at the tip and ends under the crosshair.
static void check_beam(void) {
    const float aspects[] = { 0.5f, 1.0f, 1.78f, 2.4f, 6.0f }, drops[] = { 0, 1.5f, 40 };
    for (int m = MODEL_DRILL0; m <= MODEL_DRILL2; ++m)
        for (size_t i = 0; i < sizeof aspects / sizeof *aspects; ++i)
            for (int d = 0; d < 3; ++d) {
                const mat4s beam = held_beam_mvp((model_id)m, aspects[i], 0, drops[d], 0.012f);
                const vec4s from = held_point(beam, 0, 0, 0), to = held_point(beam, 0, 0, -1);
                const vec4s tip = held_point(held_mvp((model_id)m, aspects[i], 0, drops[d]), 0, 0, MODELS[m].lo[2]);
                CHECK_NEAR(from.x, tip.x, 1e-4);
                CHECK_NEAR(from.y, tip.y, 1e-4);
                CHECK_NEAR(to.x, 0, 1e-3);
                CHECK_NEAR(to.y, 0, 1e-3);
                CHECK(to.w > from.w); // away from the player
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

// The HUD's bottom row at its widest in play: lantern, "60/60" and two-digit lamps, ladders and beacons (hud.c), in font
// pixels from the left edge, and its top from the bottom edge.
#define HUD_ROW_W 159
#define HUD_ROW_H 13

// The right hand's top outline on the screen: for each column of width 2 / COLUMNS, the highest point that any of its models
// reaches, from slices across every box. What is under it is the hand's. dx -1 is the far left of the sway, and dy 0
// the top of the bob.
#define COLUMNS 256
static int column(float x) { return (int)fminf(fmaxf((x + 1) * COLUMNS / 2, 0), COLUMNS - 1); }

static void right_hand_outline(float aspect, float top[COLUMNS]) {
    for (int i = 0; i < COLUMNS; ++i) top[i] = -1e9f;
    for (int m = MODEL_DRILL0; m < MODEL_COUNT; ++m) {
        const mat4s mvp = held_mvp((model_id)m, aspect, -1, 0);
        for (int b = 0; b < MODELS[m].count; ++b) {
            const model_box *box = &MODELS[m].boxes[b];
            for (int step = 0; step <= 256; ++step) {
                float lo = 1e9f, hi = -1e9f, up = -1e9f;
                for (int c = 0; c < 4; ++c) {
                    const vec4s v = held_point(mvp, c & 1 ? box->hi[0] : box->lo[0], c & 2 ? box->hi[1] : box->lo[1],
                                               box->lo[2] + (box->hi[2] - box->lo[2]) * step / 256);
                    if (v.w <= 0.05f) continue;
                    lo = fminf(lo, v.x); hi = fmaxf(hi, v.x); up = fmaxf(up, v.y);
                }
                if (lo > 1 || hi < -1) continue;
                for (int i = column(lo); i <= column(hi); ++i) top[i] = fmaxf(top[i], up);
            }
        }
    }
}

// From 4:3 to 21:9 the blade at rest stands in the lower left, mirrored from the picture, and its swing goes towards the middle
// and comes back, the grip cut off and never meeting the right hand. It clears the HUD's counts at their widest in the
// default 1366x768 window only: in 16:10 and 4:3 windows of that height, and at larger HUD scales, it covers the last of them.
static void check_blade(void) {
    int w, h;
    unsigned char *pixels = stbi_load(ASSETS "/sev_blade.png", &w, &h, NULL, 4);
    CHECK(pixels != NULL);
    if (!pixels) return;
    vx_mesh mesh = {0};
    const int n = sprite_extrude(&mesh, pixels, w, h);
    stbi_image_free(pixels);
    const float aspects[] = { 4.0f / 3, 16.0f / 9, 21.0f / 9 };
    for (size_t i = 0; i < sizeof aspects / sizeof *aspects; ++i) {
        const float aspect = aspects[i];
        const mat4s rest = blade_mvp(aspect, 0, 0, 0);
        const vec4s tip = held_point(rest, BLADE_TIP.x, BLADE_TIP.y, 0), end = held_point(rest, BLADE_END.x, BLADE_END.y, 0);
        CHECK(tip.w > 0.05f && end.w > 0.05f);
        CHECK(tip.x > -1 && tip.x < -0.2f && tip.y > -0.3f && tip.y < 0.4f);
        CHECK(fabsf(tip.x - end.x) * aspect < 0.15f); // upright; x in half heights, like y
        CHECK(held_point(rest, 0.5f, 1, 0).x < tip.x && held_point(rest, -0.5f, 0, 0).x > tip.x); // mirrored
        // The row in the default window, where the HUD's scale is 2.
        const bool hud = i == 1;
        const float row_right = -1 + 2 * 2.0f * HUD_ROW_W / 1366, row_top = -1 + 2 * 2.0f * HUD_ROW_H / 768;
        int on_hud = 0, on_hand = 0;
        float hand[COLUMNS];
        right_hand_outline(aspect, hand);
        float grip_top = -1e9f, mid_tip = -1e9f;
        for (int step = 0; step <= 20; ++step) {
            const float swing = step / 20.0f;
            for (int bob = 0; bob < 2; ++bob) {
                const mat4s mvp = blade_mvp(aspect, 0, bob * 1.5f, swing);
                grip_top = fmaxf(grip_top, held_point(mvp, BLADE_END.x, BLADE_END.y, 0).y);
                for (int k = 0; k < n; ++k) {
                    const float *v = mesh.items + k * VERTEX_FLOATS;
                    const vec4s p = held_point(mvp, v[0], v[1], v[2]);
                    CHECK(p.w > 0.05f);
                    if (hud && step == 0 && p.x < row_right && p.y < row_top) ++on_hud;
                    on_hand += p.y < hand[column(p.x)];
                }
            }
            if (step == 10) mid_tip = held_point(blade_mvp(aspect, 0, 0, swing), BLADE_TIP.x, BLADE_TIP.y, 0).x;
        }
        CHECK_INT(on_hud, 0);
        CHECK_INT(on_hand, 0);
        CHECK(grip_top < -1);
        CHECK(mid_tip - tip.x > 0.15f && mid_tip < 0.1f); // towards the crosshair
        const mat4s done = blade_mvp(aspect, 0, 0, 1);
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
    check_beam();
    check_sample_point();
    check_sprite();
    check_blade();
    PROBE_END();
}
