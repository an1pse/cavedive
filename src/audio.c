#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_filesystem.h>
#include "sound.h"

#define QUEUE_LOW_MS 50  // top up when less than this is queued...
#define QUEUE_FILL_MS 65 // ...to this much
#define FADE_OUT_NOW 0.1f // seconds

// Where each sound's files are: the name has a %d when it has variants, numbered from `first`.
static const struct { const char *name; int first, count; } files[SND_COUNT] = {
    [SND_CAVE_TONE] = { "cave_tone", 0, 1 },
    [SND_DRIP] = { "drip_%d", 1, 3 },
    [SND_SETTLE] = { "settle_%d", 1, 2 },
    [SND_GUST] = { "gust_%d", 1, 1 },
    [SND_STEP_SOFT] = { "step_soft_%d", 1, 3 },
    [SND_STEP_STONE] = { "step_stone_%d", 1, 3 },
    [SND_STEP_HARD] = { "step_hard_%d", 1, 3 },
    [SND_CLIMB] = { "climb_%d", 1, 2 },
    [SND_DRILL_SPINUP] = { "drill_spinup_%d", 0, 3 },
    [SND_DRILL_MOTOR] = { "drill_motor_%d", 0, 3 },
    [SND_GRIND_SOFT] = { "grind_soft", 0, 1 },
    [SND_GRIND_STONE] = { "grind_stone", 0, 1 },
    [SND_GRIND_HARD] = { "grind_hard", 0, 1 },
    [SND_BREAK] = { "break_%d", 1, 2 },
    [SND_REFUSED] = { "refused", 0, 1 },
    [SND_PICKUP_AGATE] = { "pickup_agate", 0, 1 },
    [SND_PICKUP_ITEM] = { "pickup_item", 0, 1 },
    [SND_PLACE_LAMP] = { "place_lamp", 0, 1 },
    [SND_PLACE_LADDER] = { "place_ladder", 0, 1 },
    [SND_PLACE_BEACON] = { "place_beacon_%d", 0, 6 },
    [SND_MACHINE_HUM] = { "machine_hum", 0, 1 },
    [SND_CRT_WHINE] = { "crt_whine", 0, 1 },
    [SND_KEY_CLICK] = { "key_click", 0, 1 },
    [SND_SELL] = { "sell", 0, 1 },
    [SND_BUY] = { "buy", 0, 1 },
    [SND_FLAME] = { "flame", 0, 1 },
    [SND_BREATH] = { "breath", 0, 1 },
    [SND_LOSE] = { "lose", 0, 1 },
};
#define MAX_VARIANTS 6

static const bool loops[SND_COUNT] = {
    [SND_CAVE_TONE] = true, [SND_DRILL_MOTOR] = true, [SND_GRIND_SOFT] = true, [SND_GRIND_STONE] = true,
    [SND_GRIND_HARD] = true, [SND_MACHINE_HUM] = true, [SND_CRT_WHINE] = true, [SND_FLAME] = true, [SND_BREATH] = true,
};

static mix_sound sounds[SND_COUNT][MAX_VARIANTS];
static SDL_AudioStream *stream; // NULL while audio is off
static float master = 1.0f, master_target = 1.0f, master_rate; // master_rate: units a second
static mix_listener listener = { { 0, 0, 0 }, { 1, 0, 0 } };

extern int sound_variants(sound_id id) {
    return files[id].count;
}

extern const mix_sound *sound_get(sound_id id, int variant) {
    if (!stream || id < 0 || id >= SND_COUNT || variant < 0 || variant >= files[id].count) return NULL;
    return &sounds[id][variant];
}

static void load_file(sound_id id, int variant) {
    char name[96], path[4096];
    snprintf(name, sizeof name, files[id].name, files[id].first + variant);
    const char *base = SDL_GetBasePath();
    snprintf(path, sizeof path, "%ssounds/%s.wav", base ? base : "", name);
    SDL_AudioSpec spec;
    Uint8 *data;
    Uint32 bytes;
    if (!SDL_LoadWAV(path, &spec, &data, &bytes)) {
        fprintf(stderr, "Couldn't load the sound %s: %s\n", path, SDL_GetError());
        exit(EXIT_FAILURE);
    }
    if (spec.freq != MIX_RATE || spec.channels != 1 || spec.format != SDL_AUDIO_S16) {
        fprintf(stderr, "The sound %s is not mono 16-bit 44100 Hz\n", path);
        exit(EXIT_FAILURE);
    }
    int frames = (int)(bytes / sizeof(Sint16));
    float *samples = arena_alloc(&permanent, (size_t)frames, sizeof *samples);
    const Sint16 *in = (const Sint16 *)data;
    for (int i = 0; i < frames; ++i) samples[i] = in[i] / 32768.0f;
    SDL_free(data);
    sounds[id][variant] = (mix_sound){ samples, frames, loops[id] };
}

extern bool audio_start(void) {
    const char *mute = SDL_getenv("CAVEDIVE_MUTE");
    if (mute && mute[0] && mute[0] != '0') return false;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("No sound: %s", SDL_GetError());
        return false;
    }
    SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, MIX_RATE };
    SDL_AudioStream *s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!s) {
        SDL_Log("No sound: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    for (int id = 0; id < SND_COUNT; ++id)
        for (int v = 0; v < files[id].count; ++v) load_file(id, v);
    mixer_init();
    stream = s;
    SDL_ResumeAudioStreamDevice(stream);
    return true;
}

extern void audio_fade_to(float target, float seconds) {
    if (!stream) return;
    master_target = target;
    master_rate = seconds > 0.0f ? fabsf(target - master) / seconds : 1e9f;
}

// Mixes `frames` more frames, ending at the master volume `end`, and queues them.
static void queue(int frames, float end) {
    arena_mark mark = scratch_begin();
    float *buffer = arena_alloc(&scratch, (size_t)frames * 2, sizeof *buffer);
    mixer_mix(&listener, end, buffer, frames);
    SDL_PutAudioStreamData(stream, buffer, frames * 2 * (int)sizeof *buffer);
    scratch_end(mark);
}

extern void audio_update(const mix_listener *l, float dt) {
    if (!stream) return;
    listener = *l;
    float step = master_rate * dt;
    if (fabsf(master_target - master) <= step) master = master_target;
    else master += master > master_target ? -step : step;
    int have = SDL_GetAudioStreamQueued(stream) / (int)(2 * sizeof(float));
    if (have >= MIX_RATE * QUEUE_LOW_MS / 1000) return;
    queue(MIX_RATE * QUEUE_FILL_MS / 1000 - have, master);
}

extern void audio_fade_out_now(void) {
    if (!stream) return;
    queue((int)(MIX_RATE * FADE_OUT_NOW), 0.0f);
    master = master_target = 0.0f;
}

extern void audio_stop(void) {
    if (!stream) return;
    SDL_DestroyAudioStream(stream);
    stream = NULL;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
