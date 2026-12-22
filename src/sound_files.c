#include <stdio.h>
#include "sound.h"

// Where each sound's files are: the name has a %d when it has variants, numbered from `first`.
static const struct { const char *name; int first, count; bool loops; } files[SND_COUNT] = {
    [SND_CAVE_TONE] = { .name = "cave_tone", .first = 0, .count = 1, .loops = true },
    [SND_DRIP] = { .name = "drip_%d", .first = 1, .count = 3 },
    [SND_SETTLE] = { .name = "settle_%d", .first = 1, .count = 2 },
    [SND_GUST] = { .name = "gust_%d", .first = 1, .count = 1 },
    [SND_STEP_SOFT] = { .name = "step_soft_%d", .first = 1, .count = 3 },
    [SND_STEP_STONE] = { .name = "step_stone_%d", .first = 1, .count = 3 },
    [SND_STEP_HARD] = { .name = "step_hard_%d", .first = 1, .count = 3 },
    [SND_CLIMB] = { .name = "climb_%d", .first = 1, .count = 2 },
    [SND_DRILL_SPINUP] = { .name = "drill_spinup_%d", .first = 0, .count = 3 },
    [SND_DRILL_MOTOR] = { .name = "drill_motor_%d", .first = 0, .count = 3, .loops = true },
    [SND_GRIND_SOFT] = { .name = "grind_soft", .first = 0, .count = 1, .loops = true },
    [SND_GRIND_STONE] = { .name = "grind_stone", .first = 0, .count = 1, .loops = true },
    [SND_GRIND_HARD] = { .name = "grind_hard", .first = 0, .count = 1, .loops = true },
    [SND_BREAK] = { .name = "break_%d", .first = 1, .count = 2 },
    [SND_REFUSED] = { .name = "refused", .first = 0, .count = 1 },
    [SND_PICKUP_AGATE] = { .name = "pickup_agate", .first = 0, .count = 1 },
    [SND_PICKUP_ITEM] = { .name = "pickup_item", .first = 0, .count = 1 },
    [SND_PLACE_LAMP] = { .name = "place_lamp", .first = 0, .count = 1 },
    [SND_PLACE_LADDER] = { .name = "place_ladder", .first = 0, .count = 1 },
    [SND_PLACE_BEACON] = { .name = "place_beacon_%d", .first = 0, .count = 6 },
    [SND_MACHINE_HUM] = { .name = "machine_hum", .first = 0, .count = 1, .loops = true },
    [SND_CRT_WHINE] = { .name = "crt_whine", .first = 0, .count = 1, .loops = true },
    [SND_KEY_CLICK] = { .name = "key_click", .first = 0, .count = 1 },
    [SND_SELL] = { .name = "sell", .first = 0, .count = 1 },
    [SND_BUY] = { .name = "buy", .first = 0, .count = 1 },
    [SND_FLAME] = { .name = "flame", .first = 0, .count = 1, .loops = true },
    [SND_BREATH] = { .name = "breath", .first = 0, .count = 1, .loops = true },
    [SND_LOSE] = { .name = "lose", .first = 0, .count = 1 },
    [SND_SPECTER_WHISPER] = { .name = "specter_whisper", .first = 0, .count = 1, .loops = true },
    [SND_SPECTER_HUNT] = { .name = "specter_hunt", .first = 0, .count = 1, .loops = true },
    [SND_SPECTER_HIT] = { .name = "specter_hit", .first = 0, .count = 1 },
    [SND_SPECTER_DIE] = { .name = "specter_die", .first = 0, .count = 1 },
    [SND_OVERHEAT] = { .name = "overheat", .first = 0, .count = 1 },
    [SND_BLADE_SWING] = { .name = "blade_swing", .first = 0, .count = 1 },
    [SND_BLADE_KILL] = { .name = "blade_kill", .first = 0, .count = 1 },
};

extern int sound_variants(sound_id id) {
    return files[id].count;
}

extern bool sound_loops(sound_id id) {
    return files[id].loops;
}

extern void sound_file_name(sound_id id, int variant, char *out, size_t size) {
    snprintf(out, size, files[id].name, files[id].first + variant);
}
