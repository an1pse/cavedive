#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_filesystem.h>
#include "sound.h"

#define QUEUE_LOW_MS 50  // top up when less than this is queued...
#define QUEUE_FILL_MS 65 // ...to this much
#define FADE_OUT_NOW 0.1f // seconds

#define MAX_VARIANTS 6

static mix_sound sounds[SND_COUNT][MAX_VARIANTS];
static SDL_AudioStream *stream; // NULL while audio is off
static float master = 1.0f, master_target = 1.0f, master_rate; // master_rate: units a second
static mix_listener listener = { { 0, 0, 0 }, { 1, 0, 0 } };

extern const mix_sound *sound_get(sound_id id, int variant) {
    if (!stream || id < 0 || id >= SND_COUNT || variant < 0 || variant >= sound_variants(id)) return NULL;
    return &sounds[id][variant];
}

static void load_file(sound_id id, int variant) {
    char name[96], path[4096];
    sound_file_name(id, variant, name, sizeof name);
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
    sounds[id][variant] = (mix_sound){ samples, frames, sound_loops(id) };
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
        for (int v = 0; v < sound_variants(id); ++v) load_file(id, v);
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

// Mixes `frames` more frames, ending at the master volume `end` of the player's own, and queues them.
static void queue(int frames, float end) {
    arena_mark mark = scratch_begin();
    float *buffer = arena_alloc(&scratch, (size_t)frames * 2, sizeof *buffer);
    mixer_mix(&listener, end * settings.volume / 100.0f, buffer, frames);
    for (int i = 0; i < frames * 2; ++i) buffer[i] = fmaxf(-1.0f, fminf(1.0f, buffer[i])); // loud moments clip, they don't wrap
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
