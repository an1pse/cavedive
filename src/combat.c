// Killing specters: the drill, which overheats, and the blade, which doesn't and pays. The rules only.
#include <math.h>
#include "vixx.h"

#define DRILL_KILL_TIME 1.5f // on target, at every tier
#define OFF_TARGET_TIME 0.3f // looking away this long keeps the progress
#define STREAK_TIME 20.0f    // kills this close together are in a row

combat_state combat;

extern int specter_aimed(vec3s eye, vec3s front, float reach, int keep) {
    int found = -1;
    float best = reach;
    for (size_t i = 0; i < specters.count; ++i) {
        const specter *s = &specters.items[i];
        if (s->mood == SPECTER_DYING) continue;
        float in = 0, out = reach; // the stretch of the look inside the body's box
        for (int a = 0; a < 3; ++a) {
            float lo = s->position.raw[a] - (a == 1 ? 0.0f : SPECTER_HALF_WIDTH) - eye.raw[a];
            float hi = s->position.raw[a] + (a == 1 ? SPECTER_HEIGHT : SPECTER_HALF_WIDTH) - eye.raw[a];
            if (fabsf(front.raw[a]) < 1e-6f) {
                if (lo > 0 || hi < 0) out = -1;
                continue;
            }
            float t0 = lo / front.raw[a], t1 = hi / front.raw[a];
            in = fmaxf(in, fminf(t0, t1));
            out = fminf(out, fmaxf(t0, t1));
        }
        if (in > out || (in > 0 && world_raycast_solid(eye, front, in).hit)) continue;
        if ((int)s->seed == keep) return (int)i;
        if (in > best) continue;
        best = in;
        found = (int)i;
    }
    return found;
}

extern void combat_reset(void) { combat = (combat_state){ 0 }; }

extern void combat_step(const game_state *g, float dt) {
    combat.since_kill += dt;
    if (!combat.swing_held) combat.swing = fmaxf(combat.swing - dt, 0.0f);
    if (combat.tier != g->tool_tier) { // a new drill comes cool
        combat.tier = g->tool_tier;
        combat.hot = 0;
        combat.streak = 0;
    } else if (combat.hot > 0 && (combat.hot -= dt) <= 0) {
        combat.hot = 0;
        combat.streak = 0;
    }
}

extern void combat_cancel_fight(void) {
    combat.target = 0;
    combat.progress = 0;
}

extern uint32_t combat_drilled(void) { return combat.off_target ? 0 : (uint32_t)combat.target; }

extern fight_result drill_fight(const game_state *g, int aimed, bool held, float dt) {
    if (g->held != HELD_TOOL || !held || combat.hot > 0) {
        combat_cancel_fight();
        return FIGHT_NONE;
    }
    if (aimed < 0) {
        if (!combat.target) return FIGHT_NONE;
        if ((combat.off_target += dt) <= OFF_TARGET_TIME) return FIGHT_DRILLING; // a slip: the beam stays on
        combat_cancel_fight();
        return FIGHT_NONE;
    }
    if (combat.target != (int)specters.items[aimed].seed) {
        combat.target = (int)specters.items[aimed].seed;
        combat.progress = 0;
    }
    combat.off_target = 0;
    combat.progress += dt / DRILL_KILL_TIME;
    if (combat.progress < 1.0f - 1e-4f) return FIGHT_DRILLING; // the sum of many steps falls a little short

    combat.target = 0;
    combat.progress = 0;
    combat.streak = combat.streak && combat.since_kill <= STREAK_TIME ? combat.streak + 1 : 1;
    combat.since_kill = 0;
    specter_kill((size_t)aimed, BY_DRILL);
    if (combat.streak <= g->tool_tier) return FIGHT_KILLED;
    combat.hot = OVERHEAT_TIME;
    return FIGHT_OVERHEATED;
}

extern int blade_strike(game_state *g, int aimed) {
    if (combat.swing > 0) return -1;
    combat.swing = SWING_TIME;
    if (aimed < 0 || specters.items[aimed].mood == SPECTER_DYING) return -1;
    specter_kill((size_t)aimed, BY_BLADE);
    int room = game_capacity(g) - g->carried, pay = stake_bonus(g->stake);
    if (pay > room) pay = room;
    g->carried += pay;
    return pay;
}
