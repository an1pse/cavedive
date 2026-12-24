#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vixx.h"

#define DEFAULTS { .volume = 100, .toggle_crouch = false, .fov = 50 }

game_settings settings = DEFAULTS;

// A line is a name and a whole number.
extern void settings_read(const char *path) {
    settings = (game_settings)DEFAULTS;
    FILE *f = fopen(path, "r");
    if (!f) return; // none was written yet
    char line[64];
    while (fgets(line, sizeof line, f)) {
        char *number = strchr(line, ' '), *end;
        if (!number) continue;
        *number++ = 0;
        long value = strtol(number, &end, 10);
        if (end == number || (*end && *end != '\n' && *end != '\r')) continue;
        if (strcmp(line, "volume") == 0 && value >= 0 && value <= 100) settings.volume = (int)value;
        if (strcmp(line, "toggle_crouch") == 0 && (value == 0 || value == 1)) settings.toggle_crouch = value;
        if (strcmp(line, "fov") == 0 && value >= FOV_MIN && value <= FOV_MAX) settings.fov = (int)value;
    }
    fclose(f);
}

extern bool settings_write(const char *path) {
    FILE *f = fopen(path, "w");
    bool ok = f && fprintf(f, "volume %d\ntoggle_crouch %d\nfov %d\n", settings.volume, settings.toggle_crouch, settings.fov) > 0;
    if (f && fclose(f) != 0) ok = false; // the last bytes may only be written now
    if (!ok) perror(path);
    return ok;
}
