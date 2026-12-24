#include "probe.h"

#define FILE_NAME "probe_settings.txt" // in the build folder

static void read_text(const char *text) {
    FILE *f = fopen(FILE_NAME, "w");
    CHECK(f != NULL);
    if (!f) return;
    fputs(text, f);
    fclose(f);
    settings = (game_settings){ .volume = 1, .toggle_crouch = true, .fov = 1 }; // all of it must be replaced
    settings_read(FILE_NAME);
}

static void check(int volume, bool toggle, int fov) {
    CHECK_INT(settings.volume, volume); CHECK_INT(settings.toggle_crouch, toggle); CHECK_INT(settings.fov, fov);
}

int main(void) {
    check(100, false, 50);
    settings = (game_settings){ .volume = 35, .toggle_crouch = true, .fov = 90 };
    CHECK(settings_write(FILE_NAME));
    settings = (game_settings){ 0 };
    settings_read(FILE_NAME); check(35, true, 90);

    // A damaged value falls back by itself.
    read_text(""); check(100, false, 50);
    read_text("volume 101\ntoggle_crouch 1\nfov 39\n"); check(100, true, 50);
    read_text("volume -1\ntoggle_crouch 2\nfov 91\n"); check(100, false, 50);
    read_text("volume 20x\nfov\n\nfov 99999999999999999999999\nother 3\ntoggle_crouch yes"); check(100, false, 50);
    read_text("fov 40\r\nvolume 0"); check(0, false, 40);
    read_text("a line that is a good deal longer than any buffer that a sane reader would keep for it\nvolume 60\n"); check(60, false, 50);

    remove(FILE_NAME);
    settings.volume = 5; settings_read(FILE_NAME); check(100, false, 50);
    CHECK(!settings_write("no_such_folder/settings.txt"));
    PROBE_END();
}
