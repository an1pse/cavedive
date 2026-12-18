#include "probe.h"

int main(void) {
    world_fill(STONE); placed_beacons.count = 0;
    wrld.has_machine = true; wrld.machine_light[0] = 256; wrld.machine_light[1] = 46; wrld.machine_light[2] = 253;
    vec3s eye = { 256, 46.12f, 259 };
    CHECK_NEAR(compass_heading(-90), 0, 1e-4); CHECK_NEAR(compass_heading(0), 90, 1e-4); CHECK_NEAR(compass_heading(90), 180, 1e-4);
    compass_mark m[1 + BEACON_MAX];
    int n = compass_marks(eye, -90, m, 7); // facing north, machine straight ahead
    CHECK_INT(n, 1); CHECK(m[0].kind == MARK_MACHINE); CHECK_NEAR(m[0].offset, 0, 1e-4); CHECK(!m[0].pinned); CHECK_INT(m[0].vertical, 0);
    placed_beacons.count = 0;
    da_append(&placed_beacons, ((placed_beacon){ {262, 46, 253}, 0 })); // bearing 45
    da_append(&placed_beacons, ((placed_beacon){ {266, 46, 259}, 1 })); // bearing 90: pinned right
    da_append(&placed_beacons, ((placed_beacon){ {256, 30, 265}, 2 })); // straight behind and 16 below
    n = compass_marks(eye, -90, m, 7);
    CHECK_INT(n, 4);
    CHECK_NEAR(m[1].offset, 0.5f, 1e-3); CHECK(!m[1].pinned); CHECK_INT(m[1].colour, 0);
    CHECK(m[2].pinned); CHECK_NEAR(m[2].offset, COMPASS_PIN / COMPASS_SPAN, 1e-4);
    CHECK_INT(m[3].vertical, -1);
    // facing east: the machine is 90 degrees left, so pinned left
    n = compass_marks(eye, 0, m, 7); CHECK(m[0].pinned); CHECK_NEAR(m[0].offset, -COMPASS_PIN / COMPASS_SPAN, 1e-4);
    // above
    placed_beacons.items[0].pos[1] = 60; n = compass_marks(eye, -90, m, 7); CHECK_INT(m[1].vertical, 1);
    // max caps the output
    CHECK_INT(compass_marks(eye, -90, m, 2), 2);
    // exactly behind: right end, every time
    for (int i = 0; i < 3; ++i) { n = compass_marks(eye, -90, m, 7); CHECK(m[3].pinned); CHECK(m[3].offset > 0); }
    // same column as the eye: no NaN, centred
    placed_beacons.items[0].pos[0] = 256; placed_beacons.items[0].pos[2] = 259;
    n = compass_marks(eye, -90, m, 7); CHECK(m[1].offset == m[1].offset); CHECK_NEAR(m[1].offset, 0, 1e-6);
    PROBE_END();
}
