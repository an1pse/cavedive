#include <math.h>
#include "vixx.h"

// The order of the held models: one drill for each tool tier, then the lamp, the ladder and the beacon.
#define SPRITE_LAMP 3
#define SPRITE_LADDER 4
#define SPRITE_BEACON 5
_Static_assert(SPRITE_LAMP == TOOL_TIERS, "every tool tier has a model");

// Distances are in the pose's units (HELD_OFFSET_NDC of the screen's half height), times in seconds. Nothing lifts the model above its rest, so
// that the drop of a switch is the only way it leaves the screen: every dy is zero or more, and dy grows downward.
#define SWITCH_TIME 0.2f // half of it down, half up
#define SWITCH_HALF (SWITCH_TIME / 2)
#define SWITCH_DROP 40.0f // out of sight, whatever else moves the model
#define BOB_HEIGHT 1.5f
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

// Returns how far the model is down. What is held when the old model is out of sight is what comes up.
static float switch_step(held_anim *a, int held, float dt) {
    // From rest this starts the drop. A model still on its way up turns around at the height it has.
    if (held != a->shown && a->switch_t <= SWITCH_HALF) a->switch_t = SWITCH_TIME - a->switch_t;
    a->switch_t = fmaxf(a->switch_t - dt, 0);
    if (a->switch_t <= SWITCH_HALF) a->shown = held;
    float from_rest = a->switch_t > SWITCH_HALF ? SWITCH_TIME - a->switch_t : a->switch_t;
    return from_rest / SWITCH_HALF * SWITCH_DROP;
}

extern float held_bob(const held_anim *a) { return BOB_HEIGHT * sinf(a->walked * BOB_RATE); }

extern held_pose held_step(held_anim *a, const game_state *g, float walked, float dt) {
    held_pose p = { .dy = switch_step(a, held_sprite(g), dt) };
    p.sprite = a->shown;

    // Half a wave at a time: it keeps the sine positive, and the sum small enough to stay exact.
    a->walked = fmodf(a->walked + walked, STRIDE);
    p.dy += held_bob(a);

    if (a->shown >= TOOL_TIERS) p.dx += SWAY_SIZE * sinf(g->game_time * SWAY_SPEED); // a drill is held still
    return p;
}
