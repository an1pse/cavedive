// Stand-ins for the SDL input calls that player.c and camera.c make, so probes link without SDL.
#include <SDL3/SDL.h>

const bool *SDL_GetKeyboardState(int *n) {
    static bool keys[SDL_SCANCODE_COUNT];
    if (n) *n = SDL_SCANCODE_COUNT;
    return keys;
}

SDL_MouseButtonFlags SDL_GetMouseState(float *x, float *y) {
    if (x) *x = 0.0f;
    if (y) *y = 0.0f;
    return 0;
}

// audio.c opens a device, so probes have none: every sound is missing and the event rules go on without them.
#include "sound.h"
const mix_sound *sound_get(sound_id id, int variant) {
    (void)id;
    (void)variant;
    return NULL;
}
