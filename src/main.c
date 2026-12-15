#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"

#define CARRIED_LAMP_LEVEL 8

// Debug aids:
//   CAVEDIVE_SHOT=out.ppm              save the back buffer after 30 frames and exit
//   CAVEDIVE_CAMERA="x,y,z,yaw,pitch"  override the spawn camera
//   CAVEDIVE_DARK=<0..1>               with CAVEDIVE_SHOT: no fuel, and the dark meter at this value
//   CAVEDIVE_MENU=machine|pause        with CAVEDIVE_SHOT: start with that screen open
//   CAVEDIVE_DEBUG=1                   F toggles flying, middle click places stone
static void write_screenshot(const char *path) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    unsigned char *pixels = malloc((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels);

    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); free(pixels); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y)
        fwrite(pixels + (size_t)y * w * 3, 1, (size_t)w * 3, f);
    fclose(f);
    free(pixels);
}

// The carried lamp shines from the block the eye is in.
static void carry_lamp(void) {
    vec3s eye = camera.position;
    light_set_player((int)floorf(eye.x + 0.5f), (int)floorf(eye.y + 0.5f), (int)floorf(eye.z + 0.5f),
            CARRIED_LAMP_LEVEL);
}

static void drop_mouse_motion(void) {
    camera.mouse_dx = camera.mouse_dy = 0.0f;
}

static void open_menu(menu_kind kind) {
    edit_cancel_dig();
    menu_open(&menu, kind, &game);
}

// Everything that the menus ask for, beyond buying and selling.
static void menu_act(menu_action action) {
    switch (action) {
    case ACT_NONE:
        return;
    case ACT_SAVE_QUIT:
        window_request_close();
        return; // the screen stays up for the last frame
    case ACT_NEW_GAME:
        game_new(&game);
        camera_init();
        player_spawn(world_spawn_point());
        break;
    case ACT_CLOSE:
        break;
    }
    menu.open = MENU_NONE;
    drop_mouse_motion(); // what arrived this frame, before the key that closed the menu
}

extern void on_key_down(SDL_Scancode key) {
    if (menu.open != MENU_NONE) {
        menu_act(menu_key(&menu, &game, key));
        return;
    }
    switch (key) {
    case SDL_SCANCODE_ESCAPE: open_menu(MENU_PAUSE); break;
    case SDL_SCANCODE_E: if (edit_aims_at_machine()) open_menu(MENU_MACHINE); break;
    case SDL_SCANCODE_F: player_toggle_flying(); break;
    default: break;
    }
}

int main(void) {
    const char *shot_path = getenv("CAVEDIVE_SHOT");
    int frame = 0;

    if (window_setup()) 
        return 1;

    shader_interface shader_interface = {0};
    voxel_shader_create(&shader_interface);
    shader_interface.atlas = atlas_load();
    ui_init(shader_interface.atlas);

    printf("Building Chunks...\n");
    world_generate(WORLD_SEED);
    game_new(&game);
    const char *dark_override = getenv("CAVEDIVE_DARK");
    if (shot_path && dark_override) {
        char *end;
        float dark = strtof(dark_override, &end);
        if (end == dark_override || *end || !(dark >= 0 && dark <= 1)) {
            fprintf(stderr, "CAVEDIVE_DARK must be a number from 0 to 1\n");
            return 1;
        }
        game.fuel = 0;
        game.dark = dark;
    }
    const char *menu_override = getenv("CAVEDIVE_MENU");
    if (shot_path && menu_override) {
        if (strcmp(menu_override, "machine") == 0) open_menu(MENU_MACHINE);
        else if (strcmp(menu_override, "pause") == 0) open_menu(MENU_PAUSE);
        else {
            fprintf(stderr, "CAVEDIVE_MENU must be machine or pause\n");
            return 1;
        }
    }
    light_init();
    light_rebuild_all();
    light_texture_init();
    camera_init();
    player_spawn(world_spawn_point());

    const char *camera_override = getenv("CAVEDIVE_CAMERA");
    if (camera_override) {
        vec3s eye;
        if (sscanf(camera_override, "%f,%f,%f,%f,%f", &eye.x, &eye.y, &eye.z, &camera.yaw, &camera.pitch) != 5) {
            fprintf(stderr, "CAVEDIVE_CAMERA must be \"x,y,z,yaw,pitch\"\n");
            return 1;
        }
        player_place_eye(eye);
    }
    printf("Meshing Chunks...\n");
    size_t vertex_count = 0;
    for (size_t i = 0; i < GRID_AREA; ++i) {
        chunk_mesh(&wrld.chunks[i]);
        chunk_upload(&wrld.chunks[i]);
        vertex_count += wrld.chunks[i].vertex_count;
    }
    printf("Chunks Built! %zu vertices. Firing up world.\n", vertex_count);

    timer timer = { .last_frame = GET_SECONDS, .fps_window_start = GET_SECONDS };
    while (!window_should_close()) {
        event_poll();
        timer_update(&timer);
        if (shot_path) timer.delta_time = 1.0f / 60.0f; // captures must not depend on frame timing

        game.game_time += timer.delta_time;

        if (menu.open != MENU_NONE) drop_mouse_motion();
        camera_point();
        player_update(timer.delta_time);
        edit_update(timer.delta_time);
        carry_lamp();
        light_texture_sync();

        draw(&shader_interface, game.game_time);
        int px_w, px_h;
        window_pixel_size(&px_w, &px_h);
        if (menu.open == MENU_NONE) hud_draw(&game, px_w, px_h);
        else screen_draw(&menu, &game, px_w, px_h);
        if (shot_path && ++frame == 30) {
            write_screenshot(shot_path);
            break;
        }
        window_swap();
    }

    close_window();
    return 0;
}
