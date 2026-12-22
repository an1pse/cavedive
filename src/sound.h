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
// When a one-shot reaches its end, goes straight on with `then` from its frame `start`, at `gain`, with no fade between: for a sound
// whose file ends where the next one's begins. The voice keeps its id, so stopping and gain changes carry on through it.
void mixer_chain(mix_voice_id v, const mix_sound *then, int start, float gain);
void mixer_offset(mix_voice_id v, float part); // a loop not yet mixed starts this far into its file, 0 .. 1
void mixer_stop(mix_voice_id v); // fades out, then frees
bool mixer_playing(mix_voice_id v);
// Adds the next `frames` of every voice into out (interleaved stereo, overwritten). `master` multiplies everything.
void mixer_mix(const mix_listener *l, float master, float *out, int frames);

float mix_distance_gain(float d, float max_distance); // ref / max(d, ref), fading smoothly to 0 over the last 20% before max
void mix_pan_gains(vec3s listener, vec3s right, vec3s at, float *left, float *right_gain); // equal power, horizontal

// The sounds and the device (audio.c). Only audio.c touches SDL's audio.

typedef enum {
    SND_CAVE_TONE, SND_DRIP, SND_SETTLE, SND_GUST, SND_STEP_SOFT, SND_STEP_STONE, SND_STEP_HARD, SND_CLIMB,
    SND_DRILL_SPINUP, SND_DRILL_MOTOR, SND_GRIND_SOFT, SND_GRIND_STONE, SND_GRIND_HARD, SND_BREAK, SND_REFUSED,
    SND_PICKUP_AGATE, SND_PICKUP_ITEM, SND_PLACE_LAMP, SND_PLACE_LADDER, SND_PLACE_BEACON,
    SND_MACHINE_HUM, SND_CRT_WHINE, SND_KEY_CLICK, SND_SELL, SND_BUY, SND_FLAME, SND_BREATH, SND_LOSE,
    SND_SPECTER_WHISPER, SND_SPECTER_HUNT, SND_SPECTER_HIT, SND_SPECTER_DIE, SND_OVERHEAT, SND_BLADE_SWING, SND_BLADE_KILL,
    SND_COUNT
} sound_id;

// A sound with numbered files has variants, counted from 0 here whatever the first file's number: the 3 drips, the drill's 3
// tiers, the beacon's 6 colours, and so on. NULL while audio is off (captures, probes, CAVEDIVE_MUTE=1, no device).
extern const mix_sound *sound_get(sound_id id, int variant);
extern int sound_variants(sound_id id); // sound_files.c: GL-free, so that the event rules and their probe can choose among them
extern bool sound_loops(sound_id id);
extern void sound_file_name(sound_id id, int variant, char *out, size_t size); // without folder or extension

extern bool audio_start(void); // false, and silent from then on, for capture runs' callers, CAVEDIVE_MUTE=1 or no device
// Advances the master fade, then tops the stream up to 50 to 80 ms of sound.
extern void audio_update(const mix_listener *l, float dt);
extern void audio_fade_to(float master, float seconds); // 1 is full, 0 is silent
// Fades to silence over about 0.1 s and queues it at once, for before something that stalls the frame loop.
extern void audio_fade_out_now(void);
extern void audio_stop(void);

// What plays when (sound_events.c): GL-free and SDL-free. Volumes are in a table there.

typedef enum { MENU_SOUND_KEY, MENU_SOUND_SELL, MENU_SOUND_BUY } menu_sound;

#define SPECTER_VOICES 3 // specters that have a voice at once

typedef struct {
    float dt;
    bool on_ground, on_ladder, in_menu;
    bool crouched;         // quiets the steps and rungs
    float walked;          // horizontal blocks this frame
    float climbed;         // vertical blocks this frame, on a ladder
    int floor_tier;        // block_rock_tier under the feet; -1 counts as stone
    bool drill_in_hand, dig_held;
    bool in_reach;         // the crosshair is on a block within reach
    dig_result dig;        // this frame's dig_step result
    int dig_target[3];
    int target_tier;       // the rock tier of the block being dug; -1 for lamps, ladders, beacons and caches
    fight_result fight;    // the drill on a specter
    bool refused;          // red with the drill in hand (hot included), or on a guarded block with anything in hand
    int tool_tier;
    float dark;            // the dark meter, 1 full .. 0 lost
    vec3s listener;
    bool has_lamp_near;
    vec3s nearest_lamp;    // within 6 blocks
    int n_specters;        // the living ones with a voice, nearest first
    struct { vec3s at; float anger; uint32_t seed; } near[SPECTER_VOICES];
} sound_frame;

extern void sound_events_reset(uint32_t seed); // a new session: silences everything, restarts the loops and the distant sounds
extern void sound_events_update(const sound_frame *f);
// Whether the drill's motor runs, outside a menu: it is heard by the player and by specters.
extern bool drill_running(bool drill_in_hand, bool dig_held, bool in_reach, bool refused, fight_result fight);
// One-shots, called where the thing happens.
extern void sound_broke(const int at[3], block_type what); // `what` is the block that was there
extern void sound_placed(const int at[3], block_type what, int beacon_colour);
extern void sound_menu(menu_sound kind);
extern void sound_lost(void); // the thud, then about a second with all else silent
extern void sound_specter_hit(void);
extern void sound_specter_died(vec3s at);
extern void sound_overheated(void);
extern void sound_blade(bool killed); // one swing
// Once a frame, before sound_events_update: from `specters` and f->listener, fills in the near ones, and plays the deaths since
// the last call, only the nearest SPECTER_VOICES of them.
extern void sound_hear_specters(sound_frame *f);

// For probes: told of every sound the rules start (started) and every volume they set on a loop. gain is the rule's own, before
// the volumes table.
typedef void (*sound_trace_fn)(sound_id id, int variant, float gain, bool started, bool placed, vec3s at);
extern sound_trace_fn sound_events_trace;

#endif // SOUND_H
