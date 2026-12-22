#include <string.h>
#include "probe.h"

static shroud_cube a[SHROUD_MAX_CUBES], b[SHROUD_MAX_CUBES];

static void cubes(void) {
    int n = shroud_build(a, SHROUD_MAX_CUBES);
    CHECK(n > 800 && n < SHROUD_MAX_CUBES);
    CHECK_INT(shroud_build(b, SHROUD_MAX_CUBES), n);
    CHECK(memcmp(a, b, n * sizeof *a) == 0);
    int parts[5] = {0};
    for (int i = 0; i < n; ++i) {
        const shroud_cube *c = &a[i];
        CHECK(hypotf(c->at.x, c->at.z) <= 0.95f && c->at.y >= 0 && c->at.y <= 2.4f);
        CHECK(c->part <= SHROUD_STRAND && c->size > 0 && c->edge >= 0 && c->edge <= 1);
        if (c->part <= SHROUD_STRAND) ++parts[c->part];
        // The split down the front.
        CHECK(!(c->part == SHROUD_BODY && fabsf(c->at.x) < 0.03f && fabsf(c->at.y - 1.4f) < 0.06f && c->at.z > 0.2f));
    }
    for (int i = 0; i < 5; ++i) CHECK(parts[i] > 0);
    CHECK_INT(shroud_build(b, 10), 10);
}

static void orbs(void) {
    float out_calm = 0, out_angry = 0, back = 0, front = 0;
    for (int step = 0; step < 100; ++step) {
        shroud_orb calm[SHROUD_ORBS], angry[SHROUD_ORBS];
        shroud_orbs(step * 0.37f, 0, 7, calm);
        shroud_orbs(step * 0.37f, 1, 7, angry);
        for (int i = 0; i < SHROUD_ORBS; ++i) {
            CHECK(calm[i].radius >= 0 && calm[i].radius <= 0.1f && angry[i].radius >= 0 && angry[i].radius <= 0.1f);
            if (i < 5) {
                CHECK(fabsf(calm[i].at.x) <= 0.15f && fabsf(angry[i].at.x) <= 0.15f);
                continue;
            }
            out_calm += hypotf(calm[i].at.x, calm[i].at.z);
            out_angry += hypotf(angry[i].at.x, angry[i].at.z);
            back = fminf(back, calm[i].at.z);
            front = fmaxf(front, calm[i].at.z);
        }
    }
    CHECK(out_angry > out_calm);
    CHECK(back < -0.3f && front > 0.3f);
}

int main(void) {
    cubes();
    orbs();
    PROBE_END();
}
