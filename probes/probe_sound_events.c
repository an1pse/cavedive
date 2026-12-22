#include "probe.h"
#include "sound.h"

#define MAX_TRACE 4096
static struct { sound_id id; int variant; float gain; bool started, placed; vec3s at; } log_[MAX_TRACE];
static int log_count;

static void tracer(sound_id id, int variant, float gain, bool started, bool placed, vec3s at) {
    if (log_count < MAX_TRACE) log_[log_count++] = (typeof(log_[0])){ id, variant, gain, started, placed, at };
}
static void trace_clear(void) { log_count = 0; }
static int trace_count(sound_id id) {
    int n = 0;
    for (int i = 0; i < log_count; ++i) n += log_[i].id == id && log_[i].started;
    return n;
}
static float trace_last_gain(sound_id id) {
    float g = -1;
    for (int i = 0; i < log_count; ++i) if (log_[i].id == id) g = log_[i].gain;
    return g;
}

static void check_walking_and_drill(void) {
    sound_frame f = { .dt = 1 / 60.0f, .on_ground = true, .floor_tier = 0, .dark = 1 };
    sound_events_reset(1);
    trace_clear();
    f.walked = STRIDE * 0.4f; sound_events_update(&f); CHECK_INT(trace_count(SND_STEP_SOFT), 0); // the bob is lowest half a stride in
    f.walked = STRIDE * 0.2f; sound_events_update(&f); CHECK_INT(trace_count(SND_STEP_SOFT), 1);
    f.floor_tier = 2; f.walked = STRIDE; sound_events_update(&f); CHECK_INT(trace_count(SND_STEP_HARD), 1);
    f.floor_tier = -1; f.walked = STRIDE; sound_events_update(&f); CHECK_INT(trace_count(SND_STEP_STONE), 1); // boundary and machine: stone
    f.floor_tier = 2;
    f.in_menu = true; f.walked = STRIDE * 3; sound_events_update(&f); CHECK_INT(trace_count(SND_STEP_HARD), 1); // no steps in menus
    f.in_menu = false; f.on_ladder = true; f.walked = 0; f.climbed = 0.75f; sound_events_update(&f);
    CHECK_INT(trace_count(SND_CLIMB), 1);
    f.walked = STRIDE * 3; f.climbed = 0; sound_events_update(&f); CHECK_INT(trace_count(SND_STEP_HARD), 1);   // no steps on a ladder
    f.walked = 0;
    // darkness
    f.on_ladder = false; f.dark = 0.25f; sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_BREATH), 0.75f, 1e-5);
    CHECK_NEAR(trace_last_gain(SND_CAVE_TONE), 0.3f + 0.7f * 0.25f, 1e-5);
    // the drill: spin-up once per press, the grind only while it progresses
    f.dark = 1; f.drill_in_hand = true; f.dig_held = true; f.in_reach = true; f.tool_tier = 1; sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 1);
    f.dig = DIG_PROGRESS; f.target_tier = 1;
    for (int i = 0; i < 60; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_GRIND_STONE), 1);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 1);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 1);            // after the spin-up
    f.dig = DIG_NONE; sound_events_update(&f);             // the grind stops; a new one starts with the next progress
    f.dig = DIG_PROGRESS; sound_events_update(&f);
    CHECK_INT(trace_count(SND_GRIND_STONE), 2);
    f.dig = DIG_PROGRESS; f.target_tier = 2; sound_events_update(&f);
    CHECK_INT(trace_count(SND_GRIND_HARD), 1);             // the rock's tier chooses the grind
    f.target_tier = -1; f.dig = DIG_PROGRESS; sound_events_update(&f);
    CHECK_INT(trace_count(SND_GRIND_SOFT) + trace_count(SND_GRIND_HARD) + trace_count(SND_GRIND_STONE), 3); // lamps and ladders: no grind
    // Review Focus 3: a refused press clunks once
    f.dig = DIG_NONE; f.refused = true;
    for (int i = 0; i < 60; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_REFUSED), 1);
    f.refused = false; sound_events_update(&f);
    f.refused = true; sound_events_update(&f);               // the aim crossed back onto rock it can't dig: the same press
    CHECK_INT(trace_count(SND_REFUSED), 1);
    f.dig_held = false; f.refused = false; sound_events_update(&f);
    f.dig_held = true; f.refused = true; sound_events_update(&f);
    CHECK_INT(trace_count(SND_REFUSED), 2);
    // a press that ends before the spin-up does starts no motor
    sound_events_reset(2); trace_clear();
    f = (sound_frame){ .dt = 1 / 60.0f, .dark = 1, .drill_in_hand = true, .dig_held = true, .in_reach = true };
    sound_events_update(&f);
    f.dig_held = false;
    for (int i = 0; i < 120; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 1);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 0);
    // a lamp in hand is not a drill
    sound_events_reset(3); trace_clear();
    f = (sound_frame){ .dt = 1 / 60.0f, .dark = 1, .dig_held = true, .in_reach = true };
    sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 0);
}

// One step a stride at walking speed, frame by frame, and none while standing still, wherever in the stride the player stopped.
static void check_step_cadence(void) {
    sound_frame f = { .dt = 1 / 60.0f, .on_ground = true, .dark = 1, .walked = STRIDE / 20 };
    sound_events_reset(4); trace_clear();
    for (int i = 0; i < 20 * 10; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_STEP_SOFT), 10);
    for (int stop = 0; stop < 20; ++stop) {
        f.walked = STRIDE / 20; sound_events_update(&f);
        trace_clear();
        f.walked = 0;
        for (int i = 0; i < 60; ++i) sound_events_update(&f);
        CHECK_INT(trace_count(SND_STEP_SOFT), 0);
    }
}

static void check_crouched_is_quieter(void) {
    sound_frame f = { .dt = 1 / 60.0f, .on_ground = true, .dark = 1, .walked = STRIDE };
    sound_events_reset(8); trace_clear();
    sound_events_update(&f);
    float standing = trace_last_gain(SND_STEP_SOFT);
    f.crouched = true; trace_clear(); sound_events_update(&f);
    CHECK_INT(trace_count(SND_STEP_SOFT), 1);
    CHECK_NEAR(trace_last_gain(SND_STEP_SOFT), 0.3f * standing, 1e-6);
    f.walked = 0; f.on_ground = false; f.on_ladder = true; f.climbed = 0.75f; trace_clear(); sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_CLIMB), 0.3f, 1e-6);
}

// The drill runs only with a block in reach under the crosshair.
static void check_drill_needs_target(void) {
    sound_frame f = { .dt = 1 / 60.0f, .dark = 1, .drill_in_hand = true, .dig_held = true };
    sound_events_reset(5); trace_clear();
    for (int i = 0; i < 120; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 0);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 0);
    f.in_reach = true;
    for (int i = 0; i < 120; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 1);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 1);
    // a glance past the edge of a block doesn't spin it up again
    f.in_reach = false; sound_events_update(&f);
    f.in_reach = true;  sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 1);
    CHECK_NEAR(trace_last_gain(SND_DRILL_MOTOR), 1.0f, 1e-5);
    // aimed away for longer, the motor fades out and goes quiet
    f.in_reach = false;
    for (int i = 0; i < 30; ++i) sound_events_update(&f);
    trace_clear();
    for (int i = 0; i < 30; ++i) sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_DRILL_MOTOR), -1.0f, 1e-5); // nothing heard of it
}

// Rock too hard for the drill, or agate with a full pack: the clunk alone, without the motor.
static void check_refused_is_only_a_clunk(void) {
    sound_frame f = { .dt = 1 / 60.0f, .dark = 1, .drill_in_hand = true, .dig_held = true, .in_reach = true, .refused = true };
    sound_events_reset(6); trace_clear();
    for (int i = 0; i < 120; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_REFUSED), 1);
    CHECK_INT(trace_count(SND_DRILL_SPINUP), 0);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 0);
    // the pack fills up in the middle of a press: the motor stops and the clunk says why
    sound_events_reset(6); trace_clear();
    f.refused = false; f.dig = DIG_PROGRESS;
    for (int i = 0; i < 120; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 1);
    f.refused = true; f.dig = DIG_NONE;
    for (int i = 0; i < 30; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_REFUSED), 1);
    trace_clear();
    for (int i = 0; i < 30; ++i) sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_DRILL_MOTOR), -1.0f, 1e-5); // nothing heard of it
}

static void check_distant_and_flames(void) {
    sound_frame f = { .dt = 1 / 60.0f, .on_ground = true, .dark = 1, .listener = { 100, 40, 100 } };
    sound_events_reset(7); trace_clear();
    for (int i = 0; i < 60 * 60; ++i) sound_events_update(&f);
    int n = trace_count(SND_DRIP) + trace_count(SND_SETTLE) + trace_count(SND_GUST);
    CHECK(n >= 2 && n <= 8);
    for (int i = 0; i < log_count; ++i) {
        if (log_[i].id != SND_DRIP && log_[i].id != SND_SETTLE && log_[i].id != SND_GUST) continue;
        float d = hypotf(log_[i].at.x - 100, log_[i].at.z - 100);
        CHECK(log_[i].placed && d >= 12 - 1e-3f && d <= 20 + 1e-3f);
        CHECK(log_[i].variant >= 0 && log_[i].variant < sound_variants(log_[i].id));
    }
    // in the dark they are fainter
    f.dark = 0; trace_clear();
    for (int i = 0; i < 60 * 60; ++i) sound_events_update(&f);
    for (int i = 0; i < log_count; ++i)
        if (log_[i].id == SND_DRIP && log_[i].started) CHECK_NEAR(log_[i].gain, 0.3f, 1e-5);
    // flames only near a lamp
    trace_clear();
    f.has_lamp_near = true; f.nearest_lamp = (vec3s){ 101, 40, 100 };
    sound_events_update(&f); CHECK_INT(trace_count(SND_FLAME), 1);
    sound_events_update(&f); CHECK_INT(trace_count(SND_FLAME), 1);
    f.has_lamp_near = false; sound_events_update(&f);
    f.has_lamp_near = true; sound_events_update(&f); CHECK_INT(trace_count(SND_FLAME), 2);
}

static void check_hooks(void) {
    sound_frame f = { .dt = 1 / 60.0f, .dark = 1 };
    sound_events_reset(9); trace_clear();
    int at[3] = { 1, 2, 3 };
    sound_broke(at, SOFT);
    CHECK_INT(trace_count(SND_BREAK), 1); CHECK_INT(trace_count(SND_PICKUP_AGATE), 0);
    sound_broke(at, AGATE_HARD);
    CHECK_INT(trace_count(SND_BREAK), 2); CHECK_INT(trace_count(SND_PICKUP_AGATE), 1);
    sound_broke(at, LAMP); sound_broke(at, BEACON); sound_broke(at, LADDER_PX); sound_broke(at, CACHE);
    CHECK_INT(trace_count(SND_PICKUP_ITEM), 4); CHECK_INT(trace_count(SND_BREAK), 2);
    sound_placed(at, LAMP, 0); sound_placed(at, BRIDGE_Z, 0); sound_placed(at, BEACON, 4);
    CHECK_INT(trace_count(SND_PLACE_LAMP), 1); CHECK_INT(trace_count(SND_PLACE_LADDER), 1); CHECK_INT(trace_count(SND_PLACE_BEACON), 1);
    for (int i = 0; i < log_count; ++i) if (log_[i].id == SND_PLACE_BEACON) CHECK_INT(log_[i].variant, 4);
    sound_menu(MENU_SOUND_KEY); sound_menu(MENU_SOUND_SELL); sound_menu(MENU_SOUND_BUY);
    CHECK_INT(trace_count(SND_KEY_CLICK), 1); CHECK_INT(trace_count(SND_SELL), 1); CHECK_INT(trace_count(SND_BUY), 1);
    // losing: the thud, then nothing else for a while, then everything again
    trace_clear();
    sound_lost();
    CHECK_INT(trace_count(SND_LOSE), 1);
    sound_broke(at, SOFT); sound_menu(MENU_SOUND_KEY);
    CHECK_INT(trace_count(SND_BREAK), 0); CHECK_INT(trace_count(SND_KEY_CLICK), 0);
    sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_CAVE_TONE), 0.0f, 1e-6);
    for (int i = 0; i < 60 * 4; ++i) sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_CAVE_TONE), 1.0f, 1e-5);
    sound_broke(at, SOFT); CHECK_INT(trace_count(SND_BREAK), 1);
}

static void check_specter_voices(void) {
    sound_frame f = { .dt = 1 / 60.0f, .dark = 1, .n_specters = 1, .near = { { { 10, 0, 0 }, 0, 1 } } };
    sound_events_reset(10); trace_clear();
    sound_events_update(&f); sound_events_update(&f);
    CHECK_INT(trace_count(SND_SPECTER_WHISPER), 1);
    CHECK_INT(trace_count(SND_SPECTER_HUNT), 1);
    CHECK_NEAR(trace_last_gain(SND_SPECTER_WHISPER), 1, 1e-5);
    CHECK_NEAR(trace_last_gain(SND_SPECTER_HUNT), 0, 1e-5);
    f.near[0].anger = 1; sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_SPECTER_WHISPER), 0, 1e-5);
    CHECK_NEAR(trace_last_gain(SND_SPECTER_HUNT), 1, 1e-5);
    f.near[0].anger = 0.5f; sound_events_update(&f);
    float w = trace_last_gain(SND_SPECTER_WHISPER), h = trace_last_gain(SND_SPECTER_HUNT);
    CHECK_NEAR(w * w + h * h, 1, 1e-5);

    // five near: the nearest three, however the list is ordered
    specters_clear();
    const float x[5] = { 12, 4, 20, 8, 16 };
    for (int i = 0; i < 5; ++i) specter_add((vec3s){ x[i], -SPECTER_HEIGHT / 2, 0 }, SPECTER_CALM);
    sound_events_reset(11); trace_clear();
    f = (sound_frame){ .dt = 1 / 60.0f, .dark = 1 };
    sound_hear_specters(&f);
    CHECK_INT(f.n_specters, 3);
    CHECK_NEAR(f.near[0].at.x, 4, 1e-5); CHECK_NEAR(f.near[1].at.x, 8, 1e-5); CHECK_NEAR(f.near[2].at.x, 12, 1e-5);
    sound_events_update(&f);
    CHECK_INT(trace_count(SND_SPECTER_WHISPER), 3);
    typeof(f.near[0]) first = f.near[0];
    f.near[0] = f.near[1]; f.near[1] = first;
    trace_clear(); sound_events_update(&f);
    CHECK_INT(trace_count(SND_SPECTER_WHISPER) + trace_count(SND_SPECTER_HUNT), 0);
    // one leaves the three for another: its loops stop and the newcomer's start
    specters.items[1].position.x = 100;
    sound_hear_specters(&f);
    trace_clear(); sound_events_update(&f);
    CHECK_INT(trace_count(SND_SPECTER_WHISPER), 1);
    CHECK_INT(trace_count(SND_SPECTER_HUNT), 1);
    f.n_specters = 0; trace_clear(); sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_SPECTER_WHISPER), -1, 1e-5); // stopped: nothing set on them

    // after losing, silent for as long as everything else
    f.n_specters = 1; sound_events_update(&f);
    sound_lost(); trace_clear();
    for (int i = 0; i < 100; ++i) sound_events_update(&f); // under LOST_HOLD
    for (int i = 0; i < log_count; ++i)
        if (log_[i].id == SND_SPECTER_WHISPER || log_[i].id == SND_SPECTER_HUNT) CHECK_NEAR(log_[i].gain, 0, 1e-6);
    for (int i = 0; i < 60; ++i) sound_events_update(&f);
    CHECK(trace_last_gain(SND_SPECTER_WHISPER) > 0.5f);

    // deaths: once each, only the nearest three of many, and none out of earshot
    sound_events_reset(12); trace_clear();
    for (size_t i = 0; i < specters.count; ++i) specter_kill(i, BY_LIGHT);
    sound_hear_specters(&f);
    sound_hear_specters(&f);
    CHECK_INT(f.n_specters, 0);
    CHECK_INT(trace_count(SND_SPECTER_DIE), 3);
    for (int i = 0; i < log_count; ++i) CHECK(log_[i].placed && log_[i].at.x < 17);
    specters_clear();
    specter_add((vec3s){ 30, 0, 0 }, SPECTER_CALM);
    specter_kill(0, BY_LIGHT);
    trace_clear(); sound_hear_specters(&f);
    CHECK_INT(trace_count(SND_SPECTER_DIE), 0);
}

extern const mix_sound *stub_whisper;

// Three that are first heard on the same frame must not read their file in step: a loop of one click sounds three times a turn.
static void check_voices_start_apart(void) {
    static float click[4410] = { [0] = 1 }, out[2 * 4410];
    static const mix_sound loop = { click, 4410, true };
    stub_whisper = &loop;
    sound_frame f = { .dt = 1 / 60.0f, .dark = 1, .n_specters = 3,
                      .near = { { { 1, 0, 0 }, 0, 1 }, { { 1, 0, 0 }, 0, 2 }, { { 1, 0, 0 }, 0, 3 } } };
    sound_events_reset(14);
    sound_events_update(&f);
    mix_listener L = { { 0, 0, 0 }, { 1, 0, 0 } };
    mixer_mix(&L, 1, out, 4410); // past the fade-in
    mixer_mix(&L, 1, out, 4410);
    int clicks = 0;
    for (int i = 0; i < 4410; ++i) clicks += fabsf(out[2 * i]) + fabsf(out[2 * i + 1]) > 1e-3f;
    CHECK_INT(clicks, 3);
    stub_whisper = NULL;
}

static void check_fight_sounds(void) {
    sound_frame f = { .dt = 1 / 60.0f, .dark = 1, .drill_in_hand = true, .dig_held = true, .fight = FIGHT_DRILLING };
    sound_events_reset(13); trace_clear();
    for (int i = 0; i < 90; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_DRILL_MOTOR), 1);
    sound_overheated(); f.fight = FIGHT_OVERHEATED; sound_events_update(&f);
    CHECK_INT(trace_count(SND_OVERHEAT), 1);
    CHECK(trace_last_gain(SND_DRILL_MOTOR) < 1); // fading out already
    f.fight = FIGHT_NONE; f.in_reach = true; f.refused = true;
    for (int i = 0; i < 30; ++i) sound_events_update(&f);
    CHECK_INT(trace_count(SND_REFUSED), 0);
    trace_clear(); sound_events_update(&f);
    CHECK_NEAR(trace_last_gain(SND_DRILL_MOTOR), -1, 1e-5);
    sound_blade(false); sound_blade(true); sound_specter_hit();
    CHECK_INT(trace_count(SND_BLADE_SWING), 1);
    CHECK_INT(trace_count(SND_BLADE_KILL), 1);
    CHECK_INT(trace_count(SND_SPECTER_HIT), 1);
}

int main(void) {
    sound_events_trace = tracer;
    check_walking_and_drill();
    check_step_cadence();
    check_crouched_is_quieter();
    check_drill_needs_target();
    check_refused_is_only_a_clunk();
    check_distant_and_flames();
    check_hooks();
    check_specter_voices();
    check_voices_start_apart();
    check_fight_sounds();
    PROBE_END();
}
