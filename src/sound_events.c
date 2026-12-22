#include <math.h>
#include <string.h>
#include "sound.h"

// What plays when. The mixer owns how it sounds; this file owns when, how loud and from where.

// How loud each sound is next to the others. The files are all normalised to the same peak. The drill (motor and grind) is the
// loudest thing, the cave tone sits low under everything, and the distant sounds are quiet: they are placed 12 to 20 blocks away,
// where distance takes most of their level, so theirs is higher than it looks.
static const float VOLUME[SND_COUNT] = {
    [SND_CAVE_TONE] = 0.20f, [SND_DRIP] = 2.2f, [SND_SETTLE] = 2.4f, [SND_GUST] = 2.0f,
    [SND_STEP_SOFT] = 0.35f, [SND_STEP_STONE] = 0.35f, [SND_STEP_HARD] = 0.38f, [SND_CLIMB] = 0.4f,
    [SND_DRILL_SPINUP] = 0.9f, [SND_DRILL_MOTOR] = 0.8f,
    [SND_GRIND_SOFT] = 0.75f, [SND_GRIND_STONE] = 0.8f, [SND_GRIND_HARD] = 0.85f,
    [SND_BREAK] = 0.9f, [SND_REFUSED] = 0.6f,
    [SND_PICKUP_AGATE] = 0.6f, [SND_PICKUP_ITEM] = 0.6f,
    [SND_PLACE_LAMP] = 0.55f, [SND_PLACE_LADDER] = 0.55f, [SND_PLACE_BEACON] = 0.45f,
    [SND_MACHINE_HUM] = 0.45f, [SND_CRT_WHINE] = 0.05f, [SND_KEY_CLICK] = 0.4f, [SND_SELL] = 0.5f, [SND_BUY] = 0.5f,
    [SND_FLAME] = 0.45f, [SND_BREATH] = 0.4f, [SND_LOSE] = 1.0f,
    [SND_SPECTER_WHISPER] = 0.8f, [SND_SPECTER_HUNT] = 1.2f, [SND_SPECTER_HIT] = 0.9f, [SND_SPECTER_DIE] = 1.2f,
    [SND_OVERHEAT] = 0.7f, [SND_BLADE_SWING] = 0.35f, [SND_BLADE_KILL] = 0.12f,
};

#define MAX_DISTANT 24.0f
#define MAX_MACHINE 20.0f
#define MAX_FLAME 6.0f
#define MAX_WHISPER 14.0f
#define MAX_HUNT 24.0f // and how far a death is heard
#define MAX_OTHER 16.0f

#define DISTANT_MIN_WAIT 8.0f // seconds between distant sounds
#define DISTANT_MAX_WAIT 25.0f
#define DISTANT_MIN_AT 12.0f // blocks away
#define DISTANT_MAX_AT 20.0f
#define DARK_FLOOR 0.3f // what the cave and its distant sounds keep of their level in the dark
#define CLIMB_RUNG 0.7f // blocks climbed between two sounds
#define CROUCH_STEP_GAIN 0.3f // what steps and rungs keep of their level crouched
#define MOTOR_RELEASE 0.15f // seconds the motor takes to fade out
#define DRILL_JOIN_FRAMES 1323 // where the motor loop goes on after the spin-up: 30 ms
#define SPINUP_DEFAULT 0.65f // seconds before the motor loop, when the spin-up isn't there to be measured
#define LOST_HOLD 2.0f // seconds of silence after losing: the thud, then about a second of nothing

sound_trace_fn sound_events_trace;

typedef struct {
    mix_voice_id id;
    bool on; // wanted: kept on while the sound exists, restarted if the mixer gave it up
    float from; // where in its file it starts, 0 .. 1
} loop;

static struct {
    uint32_t rng;
    loop cave, breath, hum, whine, flame, motor, grind;
    struct { uint32_t seed; loop whisper, hunt; } voices[SPECTER_VOICES]; // seed 0: free
    sound_id grind_sound;
    bool spin_pending;
    float spin_wait;
    int motor_tier;
    float motor_release; // seconds of the fade-out left; 0 when the motor isn't being released
    bool was_drill, refused_latch;
    float time, next_distant;
    float step_acc, climb_acc;
    float lost_hold;
    bool machine;
    vec3s machine_at;
} S;

static float rnd(void) { // xorshift32, in [0, 1)
    S.rng ^= S.rng << 13;
    S.rng ^= S.rng >> 17;
    S.rng ^= S.rng << 5;
    return (S.rng >> 8) / 16777216.0f;
}

static float max_distance(sound_id id) {
    switch (id) {
    case SND_DRIP: case SND_SETTLE: case SND_GUST: return MAX_DISTANT;
    case SND_MACHINE_HUM: case SND_CRT_WHINE: return MAX_MACHINE;
    case SND_FLAME: return MAX_FLAME;
    case SND_SPECTER_WHISPER: return MAX_WHISPER;
    case SND_SPECTER_HUNT: case SND_SPECTER_DIE: return MAX_HUNT;
    default: return MAX_OTHER;
    }
}

static mix_voice_id start(sound_id id, int variant, float gain, bool placed, vec3s at) {
    if (sound_events_trace) sound_events_trace(id, variant, gain, true, placed, at);
    return mixer_play(sound_get(id, variant), gain * VOLUME[id], placed, at, max_distance(id));
}

static vec3s cell_at(const int at[3]) { return (vec3s){ (float)at[0], (float)at[1], (float)at[2] }; }

static bool silenced(void) { return S.lost_hold > 0.0f; }

static void one_shot(sound_id id, int variant, float gain, bool placed, vec3s at) {
    if (silenced()) return;
    start(id, variant < 0 ? (int)(rnd() * sound_variants(id)) % sound_variants(id) : variant, gain, placed, at);
}

// Keeps a loop playing at this volume: starts it, or sets its volume and place.
static void loop_run(loop *l, sound_id id, int variant, float gain, bool placed, vec3s at) {
    bool given_up = l->on && sound_get(id, variant) && !mixer_playing(l->id); // stolen by a louder sound
    if (!l->on || given_up) {
        l->id = start(id, variant, gain, placed, at);
        mixer_offset(l->id, l->from);
        l->on = true;
        return;
    }
    if (sound_events_trace) sound_events_trace(id, variant, gain, false, placed, at);
    mixer_set_gain(l->id, gain * VOLUME[id]);
    if (placed) mixer_move(l->id, at);
}

static void loop_stop(loop *l) {
    if (l->on) mixer_stop(l->id);
    l->on = false;
}

static void silence_drill(void) {
    loop_stop(&S.motor);
    loop_stop(&S.grind);
    S.spin_pending = false;
    S.motor_release = 0.0f;
    S.was_drill = false;
}

extern void sound_events_reset(uint32_t seed) {
    mixer_init();
    S = (typeof(S)){ .rng = seed ? seed : 1 };
    S.next_distant = DISTANT_MIN_WAIT + (DISTANT_MAX_WAIT - DISTANT_MIN_WAIT) * rnd();
    S.machine = wrld.has_machine;
    S.machine_at = cell_at(wrld.machine_light);
}

static sound_id step_sound(int tier) {
    return tier == 0 ? SND_STEP_SOFT : tier == 2 ? SND_STEP_HARD : SND_STEP_STONE; // machine and boundary rock count as stone
}

static void distant(const sound_frame *f, float level) {
    float roll = rnd();
    sound_id id = roll < 0.5f ? SND_DRIP : roll < 0.8f ? SND_SETTLE : SND_GUST;
    float angle = rnd() * 2.0f * PI, d = DISTANT_MIN_AT + (DISTANT_MAX_AT - DISTANT_MIN_AT) * rnd();
    vec3s at = { f->listener.x + cosf(angle) * d, f->listener.y, f->listener.z + sinf(angle) * d };
    one_shot(id, -1, level, true, at);
}

extern bool drill_running(bool drill_in_hand, bool dig_held, bool in_reach, bool refused, fight_result fight) {
    return drill_in_hand && dig_held && (fight != FIGHT_NONE || (in_reach && !refused)); // refused: the clunk alone
}

static void drill(const sound_frame *f, float q) {
    bool overheated = f->fight == FIGHT_OVERHEATED; // the motor lets go and fades over MOTOR_RELEASE, the hiss says why, so no clunk follows it
    if (overheated) S.refused_latch = true;
    bool on = drill_running(f->drill_in_hand, f->dig_held, f->in_reach, f->refused, f->fight) && !f->in_menu && !overheated;
    int tier = f->tool_tier < 0 ? 0 : f->tool_tier > 2 ? 2 : f->tool_tier;
    if (on && !S.was_drill && S.motor_release > 0.0f && S.motor_tier == tier) {
        S.motor_release = 0.0f; // still turning, as when the aim slips past a block's edge: it picks up again without a spin-up
    } else if (on && !S.was_drill) {
        loop_stop(&S.motor);
        S.motor_release = 0.0f;
        S.motor_tier = tier;
        if (!silenced()) {
            // The motor is chained on to the spin-up inside the mixer, to the sample: the spin-up's file ends in the motor's first
            // DRILL_JOIN_FRAMES (gen_sounds.py's JOIN), so the voice goes on from there. It is the motor's voice from then on.
            S.motor.id = start(SND_DRILL_SPINUP, tier, 1.0f, false, (vec3s){ 0 });
            S.motor.on = true;
            mixer_chain(S.motor.id, sound_get(SND_DRILL_MOTOR, tier), DRILL_JOIN_FRAMES, VOLUME[SND_DRILL_MOTOR]);
            const mix_sound *s = sound_get(SND_DRILL_SPINUP, tier);
            S.spin_wait = s ? (float)s->frames / MIX_RATE : SPINUP_DEFAULT;
            S.spin_pending = true;
        }
    }
    if (!on && S.was_drill) {
        if (S.spin_pending) loop_stop(&S.motor); // let go before the motor began
        else if (S.motor.on) S.motor_release = MOTOR_RELEASE;
        S.spin_pending = false;
    }
    S.was_drill = on;

    if (S.spin_pending && on) {
        if ((S.spin_wait -= f->dt) <= 0.0f) {
            S.spin_pending = false;
            if (sound_events_trace) sound_events_trace(SND_DRILL_MOTOR, S.motor_tier, q, true, false, (vec3s){ 0 });
        }
    } else if (S.motor.on && S.motor_release > 0.0f) {
        S.motor_release -= f->dt;
        if (S.motor_release <= 0.0f) {
            S.motor_release = 0.0f;
            loop_stop(&S.motor);
        } else {
            loop_run(&S.motor, SND_DRILL_MOTOR, S.motor_tier, q * S.motor_release / MOTOR_RELEASE, false, (vec3s){ 0 });
        }
    } else if (S.motor.on && on) {
        loop_run(&S.motor, SND_DRILL_MOTOR, S.motor_tier, q, false, (vec3s){ 0 });
    }

    // The grind: only while the bit is biting rock. Lamps, ladders, beacons and caches are picked up without one.
    bool grinding = on && f->dig == DIG_PROGRESS && f->target_tier >= 0;
    if (grinding) {
        sound_id id = f->target_tier == 0 ? SND_GRIND_SOFT : f->target_tier == 1 ? SND_GRIND_STONE : SND_GRIND_HARD;
        if (S.grind.on && S.grind_sound != id) loop_stop(&S.grind);
        S.grind_sound = id;
        loop_run(&S.grind, id, 0, q, true, cell_at(f->dig_target));
    } else {
        loop_stop(&S.grind);
    }

    // One clunk for a press, however the aim moves while the button stays down.
    if (!f->dig_held || f->in_menu) S.refused_latch = false;
    if (f->refused && !f->in_menu && !S.refused_latch) {
        S.refused_latch = true;
        one_shot(SND_REFUSED, 0, 1.0f, false, (vec3s){ 0 });
    }
}

static int voice_of(uint32_t seed) {
    for (int k = 0; k < SPECTER_VOICES; ++k)
        if (S.voices[k].seed == seed) return k;
    return -1;
}

// A voice keeps its specter for as long as that one is among the near. Both loops run, cross-faded at equal power by its anger.
static void specter_voices(const sound_frame *f, float q) {
    for (int k = 0; k < SPECTER_VOICES; ++k) {
        int i = 0;
        while (i < f->n_specters && f->near[i].seed != S.voices[k].seed) ++i;
        if (i < f->n_specters) continue;
        loop_stop(&S.voices[k].whisper);
        loop_stop(&S.voices[k].hunt);
        S.voices[k].seed = 0;
    }
    for (int i = 0; i < f->n_specters; ++i) {
        int k = voice_of(f->near[i].seed);
        if (k < 0) k = voice_of(0); // there is one: at most SPECTER_VOICES are near, and the others have theirs
        S.voices[k].seed = f->near[i].seed;
        // Each from a place of its own in the file: from the same one, voices add up into one louder voice that clips.
        S.voices[k].whisper.from = S.voices[k].hunt.from = fmodf(f->near[i].seed * 0.618034f, 1.0f);
        float turn = f->near[i].anger * PI / 2;
        loop_run(&S.voices[k].whisper, SND_SPECTER_WHISPER, 0, cosf(turn) * q, true, f->near[i].at);
        loop_run(&S.voices[k].hunt, SND_SPECTER_HUNT, 0, sinf(turn) * q, true, f->near[i].at);
    }
}

// Puts s into the nearest few found so far, which are in order of distance.
static void keep_nearest(const specter *found[SPECTER_VOICES], float away[SPECTER_VOICES], int *n, const specter *s, float d) {
    int i = *n;
    while (i > 0 && away[i - 1] > d) --i;
    if (i == SPECTER_VOICES) return;
    if (*n < SPECTER_VOICES) ++*n;
    for (int j = *n - 1; j > i; --j) found[j] = found[j - 1], away[j] = away[j - 1];
    found[i] = s;
    away[i] = d;
}

static vec3s body_centre(const specter *s) { return (vec3s){ s->position.x, s->position.y + SPECTER_HEIGHT / 2, s->position.z }; }

extern void sound_hear_specters(sound_frame *f) {
    const specter *live[SPECTER_VOICES], *dead[SPECTER_VOICES];
    float live_away[SPECTER_VOICES], dead_away[SPECTER_VOICES];
    int n_live = 0, n_dead = 0;
    for (size_t i = 0; i < specters.count; ++i) {
        specter *s = &specters.items[i];
        float d = glms_vec3_distance(body_centre(s), f->listener);
        if (s->mood != SPECTER_DYING) {
            if (d < MAX_HUNT) keep_nearest(live, live_away, &n_live, s, d);
        } else if (!s->death_heard) {
            s->death_heard = true;
            if (d < MAX_HUNT) keep_nearest(dead, dead_away, &n_dead, s, d);
        }
    }
    f->n_specters = n_live;
    for (int i = 0; i < n_live; ++i) {
        f->near[i].at = body_centre(live[i]);
        f->near[i].anger = live[i]->anger;
        f->near[i].seed = live[i]->seed;
    }
    for (int i = 0; i < n_dead; ++i) sound_specter_died(body_centre(dead[i]));
}

extern void sound_events_update(const sound_frame *f) {
    if (S.lost_hold > 0.0f) S.lost_hold -= f->dt;
    float q = silenced() ? 0.0f : 1.0f; // the volume of everything that goes on, after losing
    float dark = fmaxf(0.0f, fminf(1.0f, f->dark));
    float faint = DARK_FLOOR + (1.0f - DARK_FLOOR) * dark;
    vec3s none = { 0 };

    loop_run(&S.cave, SND_CAVE_TONE, 0, faint * q, false, none);
    if (1.0f - dark > 0.01f) loop_run(&S.breath, SND_BREATH, 0, (1.0f - dark) * q, false, none);
    else loop_stop(&S.breath);
    if (S.machine) {
        loop_run(&S.hum, SND_MACHINE_HUM, 0, q, true, S.machine_at);
        loop_run(&S.whine, SND_CRT_WHINE, 0, q, true, S.machine_at);
    }
    if (f->has_lamp_near) loop_run(&S.flame, SND_FLAME, 0, q, true, f->nearest_lamp);
    else loop_stop(&S.flame);

    S.time += f->dt;
    if (S.time >= S.next_distant) {
        S.next_distant = S.time + DISTANT_MIN_WAIT + (DISTANT_MAX_WAIT - DISTANT_MIN_WAIT) * rnd();
        distant(f, faint);
    }

    float tread = f->crouched ? CROUCH_STEP_GAIN : 1.0f;
    // The held item's bob is lowest half a stride in, and it keeps counting in the air and on ladders: so does this.
    if (!f->in_menu) {
        float total = S.step_acc + f->walked;
        bool lowest = (S.step_acc < STRIDE / 2 && total >= STRIDE / 2) || total >= STRIDE * 1.5f; // passed this frame
        S.step_acc = fmodf(total, STRIDE);
        if (lowest && f->on_ground && !f->on_ladder) one_shot(step_sound(f->floor_tier), -1, tread, false, none);
    }
    if (f->on_ladder && !f->in_menu) {
        S.climb_acc += f->climbed;
        if (S.climb_acc >= CLIMB_RUNG) {
            S.climb_acc = fmodf(S.climb_acc, CLIMB_RUNG);
            one_shot(SND_CLIMB, -1, tread, false, none);
        }
    }
    drill(f, q);
    specter_voices(f, q);
}

extern void sound_broke(const int at[3], block_type what) {
    vec3s where = cell_at(at);
    if (block_rock_tier(what) < 0) { // a lamp, a ladder, a beacon or a cache comes up whole
        one_shot(SND_PICKUP_ITEM, 0, 1.0f, true, where);
        return;
    }
    one_shot(SND_BREAK, -1, 1.0f, true, where);
    if (block_is_agate(what)) one_shot(SND_PICKUP_AGATE, 0, 1.0f, true, where);
}

extern void sound_placed(const int at[3], block_type what, int beacon_colour) {
    vec3s where = cell_at(at);
    if (what == LAMP) one_shot(SND_PLACE_LAMP, 0, 1.0f, true, where);
    else if (what == BEACON) one_shot(SND_PLACE_BEACON, beacon_colour < 0 ? 0 : beacon_colour % BEACON_MAX, 1.0f, true, where);
    else if (block_is_ladder(what)) one_shot(SND_PLACE_LADDER, 0, 1.0f, true, where);
}

extern void sound_menu(menu_sound kind) {
    sound_id id = kind == MENU_SOUND_SELL ? SND_SELL : kind == MENU_SOUND_BUY ? SND_BUY : SND_KEY_CLICK;
    one_shot(id, 0, 1.0f, false, (vec3s){ 0 });
}

extern void sound_specter_hit(void) { one_shot(SND_SPECTER_HIT, 0, 1.0f, false, (vec3s){ 0 }); }

extern void sound_specter_died(vec3s at) { one_shot(SND_SPECTER_DIE, 0, 1.0f, true, at); }

extern void sound_overheated(void) { one_shot(SND_OVERHEAT, 0, 1.0f, false, (vec3s){ 0 }); }

extern void sound_blade(bool killed) { one_shot(killed ? SND_BLADE_KILL : SND_BLADE_SWING, 0, 1.0f, false, (vec3s){ 0 }); }

extern void sound_lost(void) {
    silence_drill();
    S.lost_hold = 0.0f; // so that the thud itself isn't held back
    start(SND_LOSE, 0, 1.0f, false, (vec3s){ 0 });
    S.lost_hold = LOST_HOLD;
}
