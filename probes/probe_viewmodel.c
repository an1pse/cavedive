#include <stdlib.h>
#include "probe.h"

#define FRAME (1 / 60.0f)
#define SWITCH_DROP 40.0f   // dy at which nothing of a sprite is left on the screen
#define SWITCH_SPEED 400.0f // sprite pixels per second, down and up

static held_anim at_rest(const game_state *g) {
    return (held_anim){ .shown = held_sprite(g) };
}

static game_state holding(held_item item, int tool_tier) {
    game_state g;
    game_new(&g);
    g.held = item;
    g.tool_tier = tool_tier;
    return g;
}

static void check_sprites(void) {
    game_state g;
    game_new(&g);
    CHECK_INT(held_sprite(&g), 3);
    g.tool_tier = 1; // the lamp looks the same beside any tool
    CHECK_INT(held_sprite(&g), 3);
    g.held = HELD_TOOL;
    for (int tier = 0; tier < TOOL_TIERS; ++tier) {
        g.tool_tier = tier;
        CHECK_INT(held_sprite(&g), tier);
    }
    g.ladders = 1;
    game_select(&g, HELD_LADDER);
    CHECK_INT(held_sprite(&g), 4);
    g.beacons = 1;
    game_select(&g, HELD_BEACON);
    CHECK_INT(held_sprite(&g), 5);
}

static void check_rest(void) {
    for (int tier = 0; tier < TOOL_TIERS; ++tier) {
        game_state g = holding(HELD_TOOL, tier);
        held_anim a = at_rest(&g);
        for (int i = 0; i < 30; ++i) {
            g.game_time += FRAME;
            held_pose p = held_step(&a, &g, 0, false, FRAME);
            CHECK_INT(p.sprite, tier);
            CHECK_NEAR(p.dx, 0, 0);
            CHECK_NEAR(p.dy, 0, 0);
        }
    }
}

static void check_switch(void) {
    game_state g;
    game_new(&g);
    held_anim a = at_rest(&g);
    g.held = HELD_TOOL;
    g.tool_tier = 2;
    held_pose p = held_step(&a, &g, 0, false, 0.05f); // the old sprite drops
    CHECK_INT(p.sprite, 3);
    CHECK_NEAR(p.dy, SWITCH_DROP / 2, 1e-3);
    p = held_step(&a, &g, 0, false, 0.07f); // swapped after 0.1 s
    CHECK_INT(p.sprite, 2);
    CHECK_NEAR(p.dy, SWITCH_DROP * 0.8f, 1e-3);
    for (int i = 0; i < 10; ++i) p = held_step(&a, &g, 0, false, 0.02f);
    CHECK_INT(p.sprite, 2);
    CHECK_NEAR(p.dy, 0, 1e-4);

    // a better tool from the machine comes up the same way
    g = holding(HELD_TOOL, 0);
    a = at_rest(&g);
    g.tool_tier = 1;
    p = held_step(&a, &g, 0, false, 0.05f);
    CHECK_INT(p.sprite, 0);
    p = held_step(&a, &g, 0, false, 0.1f);
    CHECK_INT(p.sprite, 1);

    // a frame as long as the whole switch ends it
    g.tool_tier = 2;
    p = held_step(&a, &g, 0, false, 0.5f);
    CHECK_INT(p.sprite, 2);
    CHECK_NEAR(p.dy, 0, 0);
}

static void check_switch_again(void) {
    // back during the drop: the same sprite goes down and comes up again
    game_state g = holding(HELD_TOOL, 0);
    held_anim a = at_rest(&g);
    g.held = HELD_LAMP;
    held_step(&a, &g, 0, false, 0.06f);
    g.held = HELD_TOOL;
    held_pose p = held_step(&a, &g, 0, false, 0.02f);
    CHECK_INT(p.sprite, 0);
    CHECK_NEAR(p.dy, 32, 1e-3);
    p = held_step(&a, &g, 0, false, 0.04f);
    CHECK_INT(p.sprite, 0);
    CHECK_NEAR(p.dy, 32, 1e-3); // on its way up

    // another one during the drop: it is the one that rises
    g = holding(HELD_TOOL, 0);
    a = at_rest(&g);
    g.held = HELD_LAMP;
    held_step(&a, &g, 0, false, 0.06f);
    g.held = HELD_TOOL;
    g.tool_tier = 2;
    p = held_step(&a, &g, 0, false, 0.06f);
    CHECK_INT(p.sprite, 2);

    // during the rise: down again from the height it had, then the other one comes up
    g = holding(HELD_TOOL, 0);
    a = at_rest(&g);
    g.held = HELD_LAMP;
    held_step(&a, &g, 0, false, 0.1f);
    p = held_step(&a, &g, 0, false, 0.07f);
    CHECK_INT(p.sprite, 3);
    CHECK_NEAR(p.dy, 12, 1e-3);
    g.held = HELD_TOOL;
    p = held_step(&a, &g, 0, false, 0);
    CHECK_INT(p.sprite, 3);
    CHECK_NEAR(p.dy, 12, 1e-3);
    p = held_step(&a, &g, 0, false, 0.01f);
    CHECK_INT(p.sprite, 3);
    CHECK_NEAR(p.dy, 16, 1e-3);
    p = held_step(&a, &g, 0, false, 0.06f);
    CHECK_INT(p.sprite, 0); // 0.07 s from 12 down to 40, so it is at the bottom now
    CHECK_NEAR(p.dy, SWITCH_DROP, 1e-3);
    p = held_step(&a, &g, 0, false, 0.1f);
    CHECK_NEAR(p.dy, 0, 1e-3);
}

// Switching as fast as the keys allow: the height never jumps, sprites change only out of sight, and it ends at rest.
static void check_switch_flicking(void) {
    srand(3);
    for (int every = 1; every <= 14; ++every) {
        game_state g = holding(HELD_TOOL, 1);
        held_anim a = at_rest(&g);
        held_pose last = held_step(&a, &g, 0, false, 0), p = last;
        const float dt = 1 / 240.0f;
        int jumps = 0, visible_swaps = 0;
        for (int i = 0; i < 2000; ++i) {
            if (every == 14 ? rand() % 9 == 0 : i % (every * 4) == 0)
                g.held = g.held == HELD_TOOL ? HELD_LAMP : HELD_TOOL;
            p = held_step(&a, &g, 0, false, dt);
            jumps += fabsf(p.dy - last.dy) > SWITCH_SPEED * dt + 1e-3f;
            visible_swaps += p.sprite != last.sprite && p.dy < 32;
            last = p;
        }
        CHECK_INT(jumps, 0);
        CHECK_INT(visible_swaps, 0);
        for (int i = 0; i < 50; ++i) p = held_step(&a, &g, 0, false, dt);
        CHECK_INT(p.sprite, held_sprite(&g));
        CHECK_NEAR(p.dy, 0, 0);
    }
}

static void check_walk(void) {
    game_state g = holding(HELD_TOOL, 0);
    held_anim a = at_rest(&g);
    held_pose p = held_step(&a, &g, 0.3f, false, FRAME);
    CHECK_NEAR(p.dy, 1.5 * sin(0.3 * 2.2), 1e-4);
    CHECK_NEAR(p.dx, 0, 0);
    p = held_step(&a, &g, 0, false, FRAME); // standing still holds the height
    CHECK_NEAR(p.dy, 1.5 * sin(0.3 * 2.2), 1e-4);
    p = held_step(&a, &g, 1.7f, false, FRAME); // into the second half wave, which also goes down
    CHECK_NEAR(p.dy, 1.5 * fabs(sin(2.0 * 2.2)), 1e-4);

    // 2,250 km on foot later, a step still moves it as much as the first one did
    for (int i = 0; i < 30000000; ++i) held_step(&a, &g, 0.075f, false, 0);
    CHECK(a.walked >= 0 && a.walked < 2);
    a.walked = fmodf(a.walked, 0.1f);
    float before = held_step(&a, &g, 0, false, 0).dy;
    CHECK(held_step(&a, &g, 0.001f, false, 0).dy > before + 0.0025f);
}

// The bit turns 6 times a second while a drill is dug with, and stands still otherwise.
static void check_spin(void) {
    game_state g; game_new(&g);
    game_select(&g, HELD_TOOL);
    held_anim a = { .shown = held_sprite(&g) };
    held_pose p = held_step(&a, &g, 0, true, 1 / 12.0f);
    CHECK_NEAR(p.spin, 180, 1e-3); // 6 turns a second
    float s = p.spin;
    p = held_step(&a, &g, 0, false, 0.5f);
    CHECK_NEAR(p.spin, s, 1e-6); // still when not digging
    p = held_step(&a, &g, 0, true, 1 / 12.0f);
    CHECK_NEAR(p.spin, 0, 1e-3); // a full turn wraps to 0
    for (int i = 0; i < 1000; ++i) {
        p = held_step(&a, &g, 0, true, 0.013f);
        CHECK(p.spin >= 0 && p.spin < 360);
    }
    s = p.spin;
    g.lamps = 1;
    game_select(&g, HELD_LAMP);
    for (int i = 0; i < 20; ++i) p = held_step(&a, &g, 0, true, 0.02f);
    CHECK_NEAR(p.spin, s, 1e-6); // the lamp never spins, and the drill on its way down has stopped
    g.tool_tier = 2;
    game_select(&g, HELD_TOOL);
    CHECK_INT(held_sprite(&g), 2);
    for (int tier = 0; tier < TOOL_TIERS; ++tier) { // every drill spins
        g = holding(HELD_TOOL, tier);
        a = at_rest(&g);
        p = held_step(&a, &g, 0, true, 1 / 24.0f);
        CHECK_NEAR(p.spin, 90, 1e-3);
    }
    for (held_item item = HELD_LAMP; item <= HELD_BEACON; ++item) {
        g = holding(item, 0);
        g.ladders = g.beacons = 1;
        a = at_rest(&g);
        for (int i = 0; i < 30; ++i) p = held_step(&a, &g, 0, true, FRAME);
        CHECK_NEAR(p.spin, 0, 0);
    }
}

static void check_drill(void) {
    for (int tier = 0; tier < TOOL_TIERS; ++tier) { // the shake is the same on all three
        game_state g = holding(HELD_TOOL, tier);
        held_anim a = at_rest(&g);
        int left = 0, right = 0;
        for (int i = 0; i < 60; ++i) {
            g.game_time = (i + 0.5f) / 30; // the middle of each thirtieth
            held_pose p = held_step(&a, &g, 0, true, 1 / 30.0f);
            CHECK_NEAR(fabsf(p.dx), 1, 0);
            CHECK_NEAR(p.dy, 0, 0);
            if (p.dx < 0) ++left;
            else ++right;
        }
        CHECK_INT(left, 30);
        CHECK_INT(right, 30);
        CHECK_NEAR(held_step(&a, &g, 0, false, FRAME).dx, 0, 0);
    }
}

static void check_sway(held_item item) {
    game_state g = holding(item, 0);
    held_anim a = at_rest(&g);
    for (int i = 0; i < 300; ++i) {
        g.game_time += FRAME;
        held_pose p = held_step(&a, &g, 0, i % 2, FRAME); // digging up what was placed doesn't shake it
        CHECK_NEAR(p.dx, sin(g.game_time * 1.7), 1e-4);
        CHECK_NEAR(p.dy, 0, 0);
    }
}

static void check_repeatable(void) {
    game_state g = holding(HELD_TOOL, 2);
    held_anim a1 = at_rest(&g), a2 = a1;
    for (int i = 0; i < 90; ++i) {
        if (i % 25 == 0) game_toggle_held(&g);
        g.game_time += FRAME;
        held_pose q1 = held_step(&a1, &g, 0.05f, true, FRAME), q2 = held_step(&a2, &g, 0.05f, true, FRAME);
        CHECK_NEAR(q1.dx, q2.dx, 0);
        CHECK_NEAR(q1.dy, q2.dy, 0);
        CHECK_INT(q1.sprite, q2.sprite);
        CHECK_NEAR(q1.spin, q2.spin, 0);
    }
}

// Nothing lifts the model above its rest, and the spin stays in a turn.
static void check_never_above_rest(void) {
    const float steps[] = { 0, 1 / 1000.0f, 1 / 240.0f, 1 / 144.0f, FRAME, 1 / 30.0f, 0.1f };
    int above = 0, odd = 0, frames = 0;
    for (size_t s = 0; s < sizeof steps / sizeof *steps; ++s)
        for (int sprite = 0; sprite <= TOOL_TIERS + 1; ++sprite)
            for (int digging = 0; digging < 2; ++digging)
                for (int walking = 0; walking < 2; ++walking)
                    for (int switching = 0; switching < 2; ++switching) {
                        // The tiers, then the lamp and the ladder, which switching also brings up.
                        held_item item = sprite < TOOL_TIERS ? HELD_TOOL : sprite == TOOL_TIERS ? HELD_LAMP : HELD_LADDER;
                        game_state g = holding(item, sprite % TOOL_TIERS);
                        g.ladders = 1;
                        held_anim a = at_rest(&g);
                        for (int i = 0; i < 2000; ++i, ++frames) {
                            g.game_time += steps[s];
                            if (switching && i % 17 == 0) game_toggle_held(&g);
                            held_pose p = held_step(&a, &g, walking ? 4.5f * steps[s] : 0, digging, steps[s]);
                            above += !(p.dy >= 0) || !(p.spin >= 0 && p.spin < 360);
                            odd += !isfinite(p.dx) || !isfinite(p.dy) || p.sprite < 0 || p.sprite > TOOL_TIERS + 1
                                || fabsf(p.dx) > 4 || p.dy > SWITCH_DROP + 1.5f + 3;
                        }
                    }
    CHECK_INT(above, 0);
    CHECK_INT(odd, 0);
    printf("%d poses swept\n", frames);
}

int main(void) {
    check_sprites();
    check_rest();
    check_switch();
    check_switch_again();
    check_switch_flicking();
    check_walk();
    check_spin();
    check_drill();
    check_sway(HELD_LAMP);
    check_sway(HELD_LADDER);
    check_sway(HELD_BEACON);
    check_repeatable();
    check_never_above_rest();
    PROBE_END();
}
