#include <math.h>
#include <stdio.h>
#include "app.h"

#define MAX_FRAME_TIME 0.1f // longest frame the game believes, so a hitch costs at most this much fuel and digging

static held_anim in_hand; // the model of what the player holds

// Shows what is in hand at once. Only later changes are animated.
extern void in_hand_reset(void) {
    in_hand = (held_anim){ .shown = held_sprite(&game) };
}

// Draws what is in hand, in the light at the eye.
static void in_hand_draw(float walked, float dt, int px_w, int px_h) {
    ivec3s eye = block_containing(camera.position);
    held_pose pose = held_step(&in_hand, &game, walked, edit_crosshair().kind == CROSSHAIR_DIGGING, dt);
    held_model_draw(pose, light_tint_at(eye.x, eye.y, eye.z, light_flicker(game.game_time)), px_w, px_h);
}

// player_update, and how many metres it moved the player over the ground.
static float walk(float dt) {
    vec3s from = player.position;
    player_update(dt);
    return hypotf(player.position.x - from.x, player.position.z - from.z);
}

// The player's own light shines from the block the eye is in.
static void carry_lamp(void) {
    ivec3s eye = block_containing(camera.position);
    light_set_player(eye.x, eye.y, eye.z, game_light_level(&game));
}

extern int app_run(void) {
    if (window_setup()) 
        return 1;

    shader_interface shader_interface = {0};
    voxel_shader_create(&shader_interface);
    shader_interface.atlas = atlas_load();
    models_gl_init(shader_interface.atlas);
    ui_init(shader_interface.atlas);
    int px_w, px_h;
    window_pixel_size(&px_w, &px_h);
    post_init(px_w, px_h);
    if (!capture_active()) audio_start(); // captures stay silent and deterministic

    printf("Building Chunks...\n");
    light_init();
    session_start();
    if (!capture_setup()) return 1;
    in_hand_reset();
    upload_world();

    mix_voice_id cave = -1; // Task 4 replaces this with the event rules
    Uint64 now = SDL_GetTicksNS();
    timer timer = { .last_frame = now, .fps_window_start = now };
    while (!window_should_close()) {
        event_poll();
        timer_update(&timer);
        // Captures must not depend on frame timing.
        float dt = capture_active() ? 1.0f / 60.0f : fminf(timer.delta_time, MAX_FRAME_TIME);

        if (menu.open != MENU_NONE) drop_mouse_motion();
        camera_point();
        float walked = walk(dt);
        edit_update(dt);
        if (menu.open == MENU_NONE) {
            game.game_time += dt;
            survival_update(dt);
        }
        carry_lamp(); // after a loss may have moved the player
        light_texture_sync();

        post_begin();
        draw(&shader_interface, game.game_time);
        post_end(1.0f - game.dark);
        window_pixel_size(&px_w, &px_h);
        if (menu.open == MENU_NONE) {
            in_hand_draw(walked, dt, px_w, px_h);
            hud_draw(&game, edit_crosshair(), px_w, px_h);
        } else {
            screen_draw(&menu, &game, px_w, px_h);
        }
        if (capture_frame()) break;
        window_swap();
        audio_update(&(mix_listener){ camera.position, camera.right }, dt);
        if (!mixer_playing(cave)) cave = mixer_play(sound_get(SND_CAVE_TONE, 0), 0.3f, false, (vec3s){ 0 }, 0);
    }

    save_game(); // however the player quit
    audio_stop();
    close_window();
    return 0;
}
