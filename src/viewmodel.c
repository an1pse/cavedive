#include <math.h>
#include "vixx.h"

// The sprites' order in the atlas: one for each tool tier, then the lamp, the ladder and the beacon.
#define SPRITE_SHOVEL 0
#define SPRITE_LAMP 3
#define SPRITE_LADDER 4
#define SPRITE_BEACON 5
_Static_assert(SPRITE_LAMP == TOOL_TIERS, "every tool tier has a sprite");

// Distances are in sprite pixels, times in seconds. Sprites are cut off at their lower edge, so nothing may lift
// one above its rest: every dy is zero or more, and dy grows downward.
#define SWITCH_TIME 0.2f // half of it down, half up
#define SWITCH_HALF (SWITCH_TIME / 2)
#define SWITCH_DROP 40.0f // out of sight, whatever else moves the sprite
#define BOB_HEIGHT 1.5f
#define BOB_RATE 2.2f // radians per metre walked
#define SWING_TIME 0.4f // the shovel, down and back
#define SWING_LEFT 4.0f
#define SWING_DOWN 3.0f
#define SHAKE_TIME (1 / 30.0f) // a drill on one side, before it jumps to the other
#define SHAKE_SIZE 1.0f
#define SWAY_SIZE 1.0f
#define SWAY_SPEED 1.7f // radians per second

extern int held_sprite(const game_state *g) {
    switch (g->held) {
    case HELD_LAMP: return SPRITE_LAMP;
    case HELD_LADDER: return SPRITE_LADDER;
    case HELD_BEACON: return SPRITE_BEACON;
    default: return g->tool_tier;
    }
}

// Returns how far the sprite is down. What is held when the old sprite is out of sight is what comes up.
static float switch_step(held_anim *a, int held, float dt) {
    // From rest this starts the drop. A sprite still on its way up turns around at the height it has.
    if (held != a->shown && a->switch_t <= SWITCH_HALF) a->switch_t = SWITCH_TIME - a->switch_t;
    a->switch_t = fmaxf(a->switch_t - dt, 0);
    if (a->switch_t <= SWITCH_HALF) a->shown = held;
    float from_rest = a->switch_t > SWITCH_HALF ? SWITCH_TIME - a->switch_t : a->switch_t;
    return from_rest / SWITCH_HALF * SWITCH_DROP;
}

// Returns how far into its stroke the shovel is, 0 to 1. A swing starts at rest, and letting go finishes it.
static float swing_step(held_anim *a, bool digging, float dt) {
    if (a->shown != SPRITE_SHOVEL || (!digging && a->swing_t == 0)) {
        a->swing_t = 0;
        return 0;
    }
    a->swing_t += dt;
    if (a->swing_t >= SWING_TIME) a->swing_t = digging ? fmodf(a->swing_t, SWING_TIME) : 0;
    return sinf(a->swing_t / SWING_TIME * PI); // half a wave, so never negative
}

extern held_pose held_step(held_anim *a, const game_state *g, float walked, bool digging, float dt) {
    held_pose p = { .dy = switch_step(a, held_sprite(g), dt) };
    p.sprite = a->shown;

    // Half a wave at a time: it keeps the sine positive, and the sum small enough to stay exact.
    a->walked = fmodf(a->walked + walked, PI / BOB_RATE);
    p.dy += BOB_HEIGHT * sinf(a->walked * BOB_RATE);

    float swing = swing_step(a, digging, dt);
    p.dx -= SWING_LEFT * swing;
    p.dy += SWING_DOWN * swing;

    if (a->shown == SPRITE_LAMP || a->shown == SPRITE_LADDER || a->shown == SPRITE_BEACON) p.dx += SWAY_SIZE * sinf(g->game_time * SWAY_SPEED);
    else if (a->shown != SPRITE_SHOVEL && digging)
        p.dx += fmodf(g->game_time, 2 * SHAKE_TIME) < SHAKE_TIME ? SHAKE_SIZE : -SHAKE_SIZE;
    return p;
}
