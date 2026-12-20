#include "probe.h"
#include "sound.h"

static float ones[1000];
static float ramp[441];

static void check_one_shot(void) {
    mix_sound s = { ones, 1000, false };
    mixer_init();
    mix_listener L = { { 0, 0, 0 }, { 1, 0, 0 } };
    static float out[2 * 2000];
    mix_voice_id v = mixer_play(&s, 0.5f, false, (vec3s){ 0 }, 0);
    mixer_mix(&L, 1.0f, out, 2000);
    CHECK_NEAR(out[0], 0.0f, 1e-6);                          // fades in from silence
    CHECK_NEAR(out[2 * 500], 0.5f * cosf(PI / 4), 1e-4);     // centred, full gain mid-sound
    CHECK_NEAR(out[2 * 999], 0.0f, 0.01f);                   // ends near silence
    CHECK(!mixer_playing(v));                                // a one-shot frees itself
    mixer_stop(v);
    mixer_set_gain(v, 9.0f);                                 // a stale id: no effect, no crash
    mixer_move(v, (vec3s){ 1, 2, 3 });
}

static void check_curves(void) {
    CHECK_NEAR(mix_distance_gain(1, 16), 1.0f, 1e-6);
    CHECK_NEAR(mix_distance_gain(4, 16), 0.5f, 1e-6);
    CHECK_NEAR(mix_distance_gain(16, 16), 0.0f, 1e-6);
    CHECK_NEAR(mix_distance_gain(40, 16), 0.0f, 1e-6);
    CHECK(mix_distance_gain(14, 16) < 2.0f / 14);            // fading
    CHECK(mix_distance_gain(14, 16) > 0.0f);
    float l, r;
    mix_pan_gains((vec3s){ 0 }, (vec3s){ 1, 0, 0 }, (vec3s){ 5, 0, 0 }, &l, &r);
    CHECK(r > 0.99f && l < 0.01f);                           // right
    mix_pan_gains((vec3s){ 0 }, (vec3s){ 1, 0, 0 }, (vec3s){ -5, 0, 0 }, &l, &r);
    CHECK(l > 0.99f && r < 0.01f);                           // left
    mix_pan_gains((vec3s){ 0 }, (vec3s){ 1, 0, 0 }, (vec3s){ 0, 0, -5 }, &l, &r);
    CHECK_NEAR(l, r, 1e-5);                                  // ahead: centred
    mix_pan_gains((vec3s){ 0 }, (vec3s){ 1, 0, 0 }, (vec3s){ 3, 0, -3 }, &l, &r);
    CHECK_NEAR(l * l + r * r, 1.0f, 1e-5);                   // equal power
    CHECK(r > l);
    // a sound at the listener's position (Review Focus 5)
    mix_pan_gains((vec3s){ 3, 4, 5 }, (vec3s){ 1, 0, 0 }, (vec3s){ 3, 4, 5 }, &l, &r);
    CHECK(l == l && r == r);
    CHECK_NEAR(l, r, 1e-6);
    CHECK_NEAR(mix_distance_gain(0, 16), 1.0f, 1e-6);
}

static void check_placed_on_listener(void) {
    mix_sound s = { ones, 1000, false };
    mixer_init();
    mix_listener L = { { 3, 4, 5 }, { 1, 0, 0 } };
    static float out[2 * 1000];
    mixer_play(&s, 1.0f, true, (vec3s){ 3, 4, 5 }, 16);
    mixer_mix(&L, 1.0f, out, 1000);
    CHECK(out[2 * 500] == out[2 * 500]);                     // no NaN
    CHECK_NEAR(out[2 * 500], out[2 * 500 + 1], 1e-6);        // centred
    CHECK_NEAR(out[2 * 500], 0.7071068f, 1e-4);              // at full distance gain
}

static void check_loop_and_stop(void) {
    mix_listener L = { { 0, 0, 0 }, { 1, 0, 0 } };
    mix_sound loop = { ramp, 441, true };
    mixer_init();
    mix_voice_id lv = mixer_play(&loop, 1, false, (vec3s){ 0 }, 0);
    static float big[2 * 4410];
    mixer_mix(&L, 1, big, 4410);
    float worst = 0;
    for (int i = 2 * 300; i < 2 * 4410 - 2; i += 2) worst = fmaxf(worst, fabsf(big[i + 2] - big[i]));
    CHECK(worst < 0.02f);                                    // no jump at any wrap
    CHECK(mixer_playing(lv));
    mixer_stop(lv);
    mixer_mix(&L, 1, big, 4410);
    for (int i = 0; i < 2 * 4410 - 2; i += 2) CHECK(fabsf(big[i + 2] - big[i]) < 0.02f); // the stop fades
    CHECK(!mixer_playing(lv));
    CHECK_NEAR(big[2 * 400], 0.0f, 1e-6);                    // and is gone
}

static void check_stealing(void) {
    mix_sound s = { ones, 1000, false };
    mix_sound held = { ramp, 441, true };
    mix_listener L = { { 0, 0, 0 }, { 1, 0, 0 } };
    mixer_init();
    mix_voice_id loud = mixer_play(&held, 1.0f, false, (vec3s){ 0 }, 0);
    mix_voice_id last = -1;
    for (int i = 0; i < MIX_VOICES + 10; ++i) last = mixer_play(&s, 0.05f + 0.001f * i, false, (vec3s){ 0 }, 0);
    CHECK(mixer_playing(loud));                              // the loud loop survives the burst
    CHECK(mixer_playing(last));                              // and a newer one-shot took a quiet voice
    static float out[2 * 256];
    mixer_mix(&L, 1, out, 256);                              // no crash
    // a one-shot quieter than every loop does not push a loop out
    mixer_init();
    for (int i = 0; i < MIX_VOICES; ++i) mixer_play(&held, 0.5f, false, (vec3s){ 0 }, 0);
    CHECK_INT(mixer_play(&s, 0.1f, false, (vec3s){ 0 }, 0), -1);
    CHECK(mixer_play(&s, 0.9f, false, (vec3s){ 0 }, 0) >= 0); // a louder one does
}

static void check_master(void) {
    mix_sound s = { ones, 1000, false };
    mix_listener L = { { 0, 0, 0 }, { 1, 0, 0 } };
    static float out[2 * 1000];
    mixer_init();
    mixer_play(&s, 1.0f, false, (vec3s){ 0 }, 0);
    mixer_mix(&L, 0.0f, out, 100);                           // silent master
    for (int i = 0; i < 200; ++i) CHECK(out[i] == 0.0f);
    mixer_mix(&L, 1.0f, out, 400);                           // ramps up inside the block, no step
    for (int i = 0; i < 2 * 400 - 2; i += 2) CHECK(fabsf(out[i + 2] - out[i]) < 0.01f);
}

static void check_chain(void) {
    static float a[1000], b[441];
    for (int i = 0; i < 1000; ++i) a[i] = 0.5f;
    for (int i = 0; i < 441; ++i) b[i] = 0.5f;
    mix_sound first = { a, 1000, false }, then = { b, 441, true };
    mix_listener L = { { 0, 0, 0 }, { 1, 0, 0 } };
    static float out[2 * 3000];
    mixer_init();
    mix_voice_id v = mixer_play(&first, 1.0f, false, (vec3s){ 0 }, 0);
    mixer_chain(v, &then, 100, 1.0f);
    mixer_mix(&L, 1, out, 3000);
    // the join is as smooth as the sounds: no fade to nothing between them, and the second goes on looping
    for (int i = 600; i < 2999; ++i) CHECK_NEAR(out[2 * i], 0.5f * 0.7071068f, 1e-4);
    CHECK(mixer_playing(v));
}

int main(void) {
    for (int i = 0; i < 1000; ++i) ones[i] = 1.0f;
    for (int i = 0; i < 441; ++i) ramp[i] = sinf(2 * PI * i / 441.0f); // one cycle: seamless
    check_one_shot();
    check_curves();
    check_placed_on_listener();
    check_loop_and_stop();
    check_stealing();
    check_master();
    check_chain();
    PROBE_END();
}
