// The ringed shroud: a torn hollow cloak with two long arms, split down the front, trailing strands, with orbs climbing inside
// the split and a ring of them circling it.
#include <math.h>
#include "vixx.h"

#define CUBE 0.056f        // the lattice step, and about a cube's size
#define SHELL_SEED 5
#define RAGGED 0.42f       // how readily cubes are torn out
#define STRAND_STEP 0.036f // between a strand's cubes, and the size of its first
#define CLIMB_SPEED 0.07f  // of the inner orbs, climbs/s
#define RING_SPEED_CALM 0.5f // radians/s
#define RING_SPEED_HUNT 2.5f
#define RING_RADIUS 0.62f
#define RING_WIDENING 0.17f

typedef struct { float dist, t; uint8_t part; } surface; // dist is negative inside

static uint32_t rng;

static float chance(void) { // mulberry32
    uint32_t t = rng += 0x6D2B79F5u;
    t = (t ^ (t >> 15)) * (t | 1);
    t ^= t + (t ^ (t >> 7)) * (t | 61);
    return ((t ^ (t >> 14)) >> 8) / 16777216.0f;
}

// The nearest of the arms' capsules: shoulder to elbow to hand.
static surface arms(vec3s p) {
    static const struct { vec3s a, b; float ra, rb; uint8_t part; } capsules[] = {
        { { -0.25f, 1.55f, 0.05f }, { -0.52f, 1.15f, 0.12f }, 0.08f, 0.055f, SHROUD_LEFT_ARM },
        { { -0.52f, 1.15f, 0.12f }, { -0.5f, 0.6f, 0.2f }, 0.055f, 0.03f, SHROUD_LEFT_ARM },
        { { 0.25f, 1.55f, 0.05f }, { 0.52f, 1.15f, 0.12f }, 0.08f, 0.055f, SHROUD_RIGHT_ARM },
        { { 0.52f, 1.15f, 0.12f }, { 0.5f, 0.6f, 0.2f }, 0.055f, 0.03f, SHROUD_RIGHT_ARM },
    };
    surface best = { .dist = INFINITY };
    for (size_t i = 0; i < sizeof capsules / sizeof *capsules; ++i) {
        vec3s d = glms_vec3_sub(capsules[i].b, capsules[i].a), q = glms_vec3_sub(p, capsules[i].a);
        float t = fminf(fmaxf(glms_vec3_dot(q, d) / glms_vec3_norm2(d), 0), 1);
        float dist = glms_vec3_distance(q, glms_vec3_scale(d, t)) - (capsules[i].ra + (capsules[i].rb - capsules[i].ra) * t);
        if (dist < best.dist) best = (surface){ dist, t, capsules[i].part };
    }
    return best;
}

// The cloak and the arms together.
static surface shroud(vec3s p) {
    surface s = { .dist = INFINITY };
    const float a = atan2f(p.z, p.x), u = (2.15f - p.y) / 1.75f; // 0 at the crown of the hood, 1 at the hem
    if (u >= 0 && u < 1 + 0.16f * sinf(a * 5 + 1) + 0.1f * sinf(a * 9)) {
        float radius = u < 0.2f ? 0.2f * sqrtf(u / 0.2f) + 0.02f : 0.22f + 0.3f * powf(fminf(1, (u - 0.2f) / 0.8f), 1.3f);
        float r = hypotf(p.x, p.z * 1.25f);
        float split = 0.15f * sinf(PI * fminf(1, fmaxf(0, (2.02f - p.y) / 1.2f)));
        if (!(p.z > 0 && fabsf(p.x) < split))
            s = (surface){ fmaxf(r - radius, radius - 0.09f - r), fmaxf(0, u - 0.45f), p.y < 1.1f ? SHROUD_HEM : SHROUD_BODY };
    }
    surface arm = arms(p);
    return arm.dist < s.dist ? arm : s;
}

extern int shroud_build(shroud_cube out[], int max) {
    int n = 0;
    rng = SHELL_SEED;
    // A ragged shell of cubes, two deep.
    for (float y = 0.15f; y < 2.35f; y += CUBE)
        for (float x = -0.9f; x <= 0.9f; x += CUBE)
            for (float z = -0.55f; z <= 0.55f; z += CUBE) {
                surface s = shroud((vec3s){ x, y, z });
                float edge = 1 + s.dist / CUBE; // 1 at the surface
                if (s.dist > 0 || edge < -1) continue;
                float e = fmaxf(0, edge);
                bool cloak = s.part == SHROUD_BODY || s.part == SHROUD_HEM;
                // Torn most at the hem, and the right arm more than the left.
                float tear = (cloak ? 0.9f : s.part * 0.3f) * (s.t > 0 ? s.t : 0.3f);
                if (chance() < RAGGED * (0.25f + 0.75f * e) * (0.5f + tear)) continue;
                float size = CUBE * (0.8f + chance() * 0.5f);
                e *= chance() < 0.5f ? 1 : 0.25f;
                float h = chance(), k = chance();
                if (n < max) out[n++] = (shroud_cube){ { x, y, z }, size, fminf(e, 1), h, k, s.t, s.part };
            }

    static const struct { vec3s root; float length; } strands[] = {
        { { -0.5f, 0.58f, 0.2f }, 0.4f }, { { 0.5f, 0.58f, 0.2f }, 0.4f }, // the hands'
        { { -0.3f, 0.42f, 0.1f }, 0.3f }, { { 0.3f, 0.42f, -0.05f }, 0.32f }, { { 0.05f, 0.4f, 0.25f }, 0.3f }, // the hem's
    };
    for (int j = 0; j < (int)(sizeof strands / sizeof *strands); ++j) {
        const int cubes = (int)(strands[j].length / STRAND_STEP);
        for (int i = 0; i < cubes; ++i) {
            if ((i * 7 + j + 1) % 9 == 0) continue; // a break
            float u = (float)i / cubes, drop = strands[j].length * u;
            vec3s at = strands[j].root;
            at.y -= drop;
            if (n < max)
                out[n++] = (shroud_cube){ at, STRAND_STEP * (1 - 0.45f * u), 0, (j + 1) / 8.0f, drop, u, SHROUD_STRAND };
        }
    }
    return n;
}

static vec3s ring_at(float time, int i, float speed, float radius) {
    float a = i / 8.0f * 2 * PI + time * speed + 0.25f * sinf(i * 2.7f);
    float r = radius + 0.05f * sinf(i * 1.9f + time);
    return (vec3s){ r * cosf(a), 1.33f + 0.16f * cosf(a) + r * 0.34f * sinf(a), 0.04f + r * 0.9f * sinf(a) };
}

extern void shroud_orbs(float time, float anger, uint32_t seed, shroud_orb out[SHROUD_ORBS]) {
    static const float ring_size[8] = { 0.066f, 0.034f, 0.05f, 0.03f, 0.06f, 0.038f, 0.03f, 0.052f };
    time += seed * 1.7f;
    const float swell = 1 + 0.1f * anger;
    for (int i = 0; i < SHROUD_ORBS; ++i) {
        float radius;
        if (i < 5) { // climbing inside the split, fading in at the bottom and out at the top
            float u = time * CLIMB_SPEED + i / 5.0f;
            u -= floorf(u);
            out[i].at = (vec3s){ 0.05f * sinf(i * 2.3f + time * 0.7f), 0.75f + 1.15f * u, 0.12f + 0.04f * cosf(i * 3.0f) };
            radius = (0.05f + 0.035f * ((i * 2) % 3) / 2) * fminf(1, fminf(6 * u, 6 * (1 - u)));
        } else {
            // Both rings, and between them by the anger: one angle at a changing speed would leap with a large time.
            vec3s calm = ring_at(time, i - 5, RING_SPEED_CALM, RING_RADIUS);
            vec3s hunt = ring_at(time, i - 5, RING_SPEED_HUNT, RING_RADIUS + RING_WIDENING);
            out[i].at = glms_vec3_lerp(calm, hunt, anger);
            radius = ring_size[i - 5];
        }
        out[i].radius = fmaxf(radius, 0) * swell * (1 + 0.06f * sinf(time * 4 + out[i].at.y * 9));
    }
}
