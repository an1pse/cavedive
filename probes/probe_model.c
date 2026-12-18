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
    CHECK_NEAR(q.z, 249.5f, 1e-5);
}

int main(void) {
    check_emit();
    check_bounds();
    check_gems();
    check_sample_point();
    PROBE_END();
}
