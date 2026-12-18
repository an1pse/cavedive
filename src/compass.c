#include <math.h>
#include "vixx.h"

#define RAD_TO_DEG 57.29577951308232f

float compass_heading(float yaw_deg) {
    float h = fmodf(yaw_deg + 90.0f, 360.0f);
    return h < 0 ? h + 360.0f : h;
}

// Degrees clockwise from north, in [0, 360); the heading itself when the target is straight above or below.
static float bearing(float dx, float dz, float heading) {
    if (dx == 0 && dz == 0) return heading;
    float b = atan2f(dx, -dz) * RAD_TO_DEG;
    return b < 0 ? b + 360.0f : b;
}

static compass_mark mark_for(compass_mark_kind kind, int colour, vec3s eye, vec3s at, float heading) {
    float rel = fmodf(bearing(at.x - eye.x, at.z - eye.z, heading) - heading, 360.0f);
    if (rel <= -180.0f) rel += 360.0f;
    else if (rel > 180.0f) rel -= 360.0f;
    compass_mark m = { .kind = kind, .colour = colour, .offset = rel / COMPASS_SPAN };
    m.pinned = fabsf(rel) > COMPASS_PIN;
    if (m.pinned) m.offset = (rel > 0 ? COMPASS_PIN : -COMPASS_PIN) / COMPASS_SPAN;
    float dy = at.y - eye.y;
    m.vertical = dy > COMPASS_VERTICAL ? 1 : dy < -COMPASS_VERTICAL ? -1 : 0;
    return m;
}

int compass_marks(vec3s eye, float yaw_deg, compass_mark out[], int max) {
    const float heading = compass_heading(yaw_deg);
    int n = 0;
    if (wrld.has_machine && n < max) {
        vec3s at = { (float)wrld.machine_light[0], (float)wrld.machine_light[1], (float)wrld.machine_light[2] };
        out[n++] = mark_for(MARK_MACHINE, 0, eye, at, heading);
    }
    for (size_t i = 0; i < placed_beacons.count && n < max; ++i) {
        const placed_beacon *b = &placed_beacons.items[i];
        vec3s at = { (float)b->pos[0], (float)b->pos[1], (float)b->pos[2] };
        out[n++] = mark_for(MARK_BEACON, b->colour, eye, at, heading);
    }
    return n;
}
