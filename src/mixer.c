#include <math.h>
#include "sound.h"

typedef struct {
    const mix_sound *sound;
    bool active, placed, stopping;
    int gen;          // which use of this slot an id belongs to
    int pos;          // next frame of the sound
    int fade_in;      // frames faded in so far
    int fade_out;     // frames faded out so far, once stopping
    float gain;
    const mix_sound *next; // chained on at the end of this one
    int next_pos;
    float next_gain;
    vec3s at;
    float max_distance;
    float gl, gr;     // the gains the last block ended on; -1 before the first block
} voice;

static voice voices[MIX_VOICES];
static vec3s last_listener;   // where the listener was in the last block, for ranking voices
static float last_master = -1.0f;

static float smooth01(float t) { return t * t * (3.0f - 2.0f * t); }

float mix_distance_gain(float d, float max_distance) {
    float g = MIX_REF_DISTANCE / fmaxf(d, MIX_REF_DISTANCE);
    if (max_distance <= 0.0f) return g;
    if (d >= max_distance) return 0.0f;
    float fade = 0.2f * max_distance;
    if (d > max_distance - fade) g *= smooth01((max_distance - d) / fade);
    return g;
}

void mix_pan_gains(vec3s listener, vec3s right, vec3s at, float *left, float *right_gain) {
    float dx = at.x - listener.x, dz = at.z - listener.z;
    float dl = sqrtf(dx * dx + dz * dz), rl = sqrtf(right.x * right.x + right.z * right.z);
    float pan = 0.0f; // on top of the listener, or no usable right vector: centred
    if (dl > 1e-4f && rl > 1e-4f) pan = (dx * right.x + dz * right.z) / (dl * rl);
    pan = fmaxf(-1.0f, fminf(1.0f, pan));
    *left = cosf((pan + 1.0f) * PI / 4.0f);
    *right_gain = sinf((pan + 1.0f) * PI / 4.0f);
}

static float distance_to(vec3s a, vec3s b) {
    float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return sqrtf(x * x + y * y + z * z);
}

// What the voice is worth now, for deciding which one to give up.
static float effective_gain(const voice *v) {
    if (v->stopping) return 0.0f;
    return v->placed ? v->gain * mix_distance_gain(distance_to(last_listener, v->at), v->max_distance) : v->gain;
}

static voice *find(mix_voice_id id) {
    if (id < 0) return NULL;
    voice *v = &voices[id % MIX_VOICES];
    return v->active && v->gen == id / MIX_VOICES ? v : NULL;
}

void mixer_init(void) {
    for (int i = 0; i < MIX_VOICES; ++i) voices[i] = (voice){ .gen = voices[i].gen };
    last_listener = (vec3s){ 0 };
    last_master = -1.0f;
}

mix_voice_id mixer_play(const mix_sound *s, float gain, bool placed, vec3s at, float max_distance) {
    if (!s || !s->samples || s->frames <= 0) return -1;
    float eff = placed ? gain * mix_distance_gain(distance_to(last_listener, at), max_distance) : gain;
    int slot = -1;
    for (int i = 0; i < MIX_VOICES; ++i) {
        if (!voices[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        float lowest = 0.0f;
        for (int i = 0; i < MIX_VOICES; ++i) {
            float e = effective_gain(&voices[i]);
            if (slot < 0 || e < lowest) { slot = i; lowest = e; }
        }
        if (voices[slot].sound->loops && !s->loops && eff < lowest) return -1;
    }
    int gen = (voices[slot].gen + 1) & 0xFFFFF;
    voices[slot] = (voice){ .sound = s, .active = true, .placed = placed, .gen = gen, .gain = gain, .at = at,
                            .max_distance = max_distance, .gl = -1.0f, .gr = -1.0f };
    return gen * MIX_VOICES + slot;
}

void mixer_move(mix_voice_id id, vec3s at) {
    voice *v = find(id);
    if (v) v->at = at;
}

void mixer_set_gain(mix_voice_id id, float gain) {
    voice *v = find(id);
    if (v) v->gain = gain;
}

void mixer_chain(mix_voice_id id, const mix_sound *then, int start, float gain) {
    voice *v = find(id);
    if (v && then && start >= 0 && start < then->frames && !v->sound->loops) {
        v->next = then;
        v->next_pos = start;
        v->next_gain = gain;
    }
}

void mixer_offset(mix_voice_id id, float part) {
    voice *v = find(id);
    if (v) v->pos = (int)(part * v->sound->frames) % v->sound->frames;
}

void mixer_stop(mix_voice_id id) {
    voice *v = find(id);
    if (v) v->stopping = true;
}

bool mixer_playing(mix_voice_id id) {
    voice *v = find(id);
    return v && !v->stopping;
}

void mixer_mix(const mix_listener *l, float master, float *out, int frames) {
    for (int i = 0; i < 2 * frames; ++i) out[i] = 0.0f;
    last_listener = l->position;
    float m0 = last_master < 0.0f ? master : last_master;
    last_master = master;
    for (int k = 0; k < MIX_VOICES; ++k) {
        voice *v = &voices[k];
        if (!v->active) continue;
        float tl = 0.7071068f * v->gain, tr = tl; // centred: cos(PI / 4) on both sides
        if (v->placed) {
            float pl, pr, d = mix_distance_gain(distance_to(l->position, v->at), v->max_distance);
            mix_pan_gains(l->position, l->right, v->at, &pl, &pr);
            tl = v->gain * d * pl;
            tr = v->gain * d * pr;
        }
        float l0 = v->gl < 0.0f ? tl : v->gl, r0 = v->gr < 0.0f ? tr : v->gr;
        for (int i = 0; i < frames && v->active; ++i) {
            const mix_sound *s = v->sound;
            float t = (float)i / (float)frames;
            float e = 1.0f;
            if (v->fade_in < MIX_FADE_FRAMES) e = (float)v->fade_in++ / MIX_FADE_FRAMES;
            if (!s->loops && !v->next) { // a chained sound goes straight on
                int left = s->frames - 1 - v->pos;
                if (left < MIX_FADE_FRAMES) e = fminf(e, (float)left / MIX_FADE_FRAMES);
            }
            if (v->stopping) e *= 1.0f - (float)v->fade_out++ / MIX_FADE_FRAMES;
            float x = s->samples[v->pos] * e * (m0 + (master - m0) * t);
            out[2 * i] += x * (l0 + (tl - l0) * t);
            out[2 * i + 1] += x * (r0 + (tr - r0) * t);
            if (++v->pos >= s->frames) {
                if (s->loops) v->pos = 0;
                else if (v->next) {
                    v->sound = v->next;
                    v->pos = v->next_pos;
                    v->gain = v->next_gain;
                    v->next = NULL;
                } else v->active = false;
            }
            if (v->stopping && v->fade_out >= MIX_FADE_FRAMES) v->active = false;
        }
        v->gl = tl;
        v->gr = tr;
    }
}
