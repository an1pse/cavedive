#ifndef SOUND_H
#define SOUND_H

#include "vixx.h"

// The mixer (mixer.c): GL-free and SDL-free. It fills stereo float buffers from a pool of voices, and knows nothing of the
// sound device. Sounds are mono. Nothing is resampled: a sound plays as it is stored.

#define MIX_RATE 44100
#define MIX_VOICES 32
#define MIX_FADE_FRAMES 220 // 5 ms: every start, stop and end of a one-shot fades over this
#define MIX_REF_DISTANCE 2.0f // blocks: nearer than this a placed sound is at full volume

typedef struct {
    const float *samples;
    int frames;
    bool loops;
} mix_sound;

typedef struct {
    vec3s position;
    vec3s right; // the camera's right vector; only its horizontal part is used
} mix_listener;

typedef int mix_voice_id; // -1 for none; a stale id (its voice ended or was reused) does nothing

void mixer_init(void); // all voices free
// Starts a sound at `gain`. An unplaced sound is centred, at its own volume. A placed one takes its volume and balance from
// where it is, and is silent beyond max_distance. With the pool full, the voice with the lowest current volume is replaced,
// unless that is a loop and the new sound is a quieter one-shot: then nothing starts and the result is -1.
mix_voice_id mixer_play(const mix_sound *s, float gain, bool placed, vec3s at, float max_distance);
void mixer_move(mix_voice_id v, vec3s at);
void mixer_set_gain(mix_voice_id v, float gain);
void mixer_stop(mix_voice_id v); // fades out, then frees
bool mixer_playing(mix_voice_id v);
// Adds the next `frames` of every voice into out (interleaved stereo, overwritten). `master` multiplies everything.
void mixer_mix(const mix_listener *l, float master, float *out, int frames);

float mix_distance_gain(float d, float max_distance); // ref / max(d, ref), fading smoothly to 0 over the last 20% before max
void mix_pan_gains(vec3s listener, vec3s right, vec3s at, float *left, float *right_gain); // equal power, horizontal

#endif // SOUND_H
