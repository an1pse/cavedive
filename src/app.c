#include <math.h>
#include <stdio.h>
#include "app.h"

#define MAX_FRAME_TIME 0.1f // longest frame the game believes, so a hitch costs at most this much fuel and digging

static held_anim in_hand; // the model of what the player holds

// Shows what is in hand at once. Only later changes are animated.
extern void in_hand_reset(void) {
    in_hand = (held_anim){ .shown = held_sprite(&game) };
}

// Draws what is in hand, and the blade once owned, in the light at the eye.
static void in_hand_draw(float walked, float dt, int px_w, int px_h) {
    ivec3s eye = block_containing(camera.position);
    held_pose pose = held_step(&in_hand, &game, walked, edit_crosshair().kind == CROSSHAIR_DIGGING, dt);
    float heat = pose.sprite < TOOL_TIERS ? combat.hot / OVERHEAT_TIME : 0; // only a drill glows
    vec3s tint = light_tint_at(eye.x, eye.y, eye.z, light_flicker(game.game_time));
    held_model_draw(pose, tint, heat, px_w, px_h);
    float swing = combat.swing > 0 ? 1.0f - combat.swing / SWING_TIME : 0;
    // It walks with the right hand, but has no part in that hand's switches and shakes.
    if (game.has_blade) blade_draw(0, held_bob(&in_hand), swing, tint, px_w, px_h);
}

static float climbed; // blocks the last walk moved the player up or down a ladder

// player_update, and how many metres it moved the player over the ground.
static float walk(float dt) {
    vec3s from = player.position;
    player_update(dt);
    climbed = player_on_ladder() ? fabsf(player.position.y - from.y) : 0.0f;
    return hypotf(player.position.x - from.x, player.position.z - from.z);
}

#define LAMP_HEARD 6 // blocks: a lamp's flame is heard from this far

// The nearest lamp within earshot of the eye, if any.
static bool lamp_near(vec3s eye, vec3s *at) {
    ivec3s c = block_containing(eye);
    float best = (LAMP_HEARD + 1.0f) * (LAMP_HEARD + 1.0f);
    bool found = false;
    for (int z = c.z - LAMP_HEARD; z <= c.z + LAMP_HEARD; ++z)
        for (int y = c.y - LAMP_HEARD; y <= c.y + LAMP_HEARD; ++y)
            for (int x = c.x - LAMP_HEARD; x <= c.x + LAMP_HEARD; ++x) {
                if (world_get_block(x, y, z) != LAMP) continue;
                float d = (x - eye.x) * (x - eye.x) + (y - eye.y) * (y - eye.y) + (z - eye.z) * (z - eye.z);
                if (d >= best) continue;
                best = d;
                *at = (vec3s){ (float)x, (float)y, (float)z };
                found = true;
            }
    return found;
}

// What the sound rules need to know of this frame.
static void sound_step(float walked, float dt) {
    bool in_menu = menu.open != MENU_NONE;
    dig_report r = in_menu ? (dig_report){0} : edit_dig_report();
    ivec3s under = block_containing((vec3s){ player.position.x, player.position.y - 0.1f, player.position.z });
    sound_frame f = {
        .dt = dt, .on_ground = player.on_ground, .on_ladder = player_on_ladder(), .in_menu = in_menu,
        .crouched = player.crouched,
        .walked = walked, .climbed = climbed, .floor_tier = block_rock_tier(world_get_block(under.x, under.y, under.z)),
        .drill_in_hand = game.held == HELD_TOOL, .dig_held = r.button, .in_reach = r.in_reach, .dig = r.result,
        .dig_target = { r.target[0], r.target[1], r.target[2] }, .target_tier = r.tier, .fight = r.fight, .refused = r.refused,
        .tool_tier = game.tool_tier, .dark = game.dark, .listener = camera.position,
    };
    f.has_lamp_near = lamp_near(camera.position, &f.nearest_lamp);
    sound_hear_specters(&f);
    sound_events_update(&f);
}

// The specters hear what the player did in this frame, and their hits land.
static void specter_step(float walked, float dt) {
    dig_report r = edit_dig_report();
    bool drilling = drill_running(game.held == HELD_TOOL, r.button, r.in_reach, r.refused, r.fight);
    specter_frame f = { .dt = dt, .feet = player.position,
                        .noise = player_noise(&player, walked, climbed, dt, drilling),
                        .drilled = combat_drilled() };
    if (specters_update(&f)) session_hurt();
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
    specters_gl_init();
    blade_gl_init();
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

    Uint64 now = SDL_GetTicksNS();
    timer timer = { .last_frame = now, .fps_window_start = now };
    while (!window_should_close()) {
        event_poll();
        pointer_update();
        timer_update(&timer);
        // Captures must not depend on frame timing.
        float dt = capture_active() ? 1.0f / 60.0f : fminf(timer.delta_time, MAX_FRAME_TIME);

        if (menu.open != MENU_NONE) drop_mouse_motion();
        camera_point();
        float walked = walk(dt);
        edit_update(dt);
        if (menu.open == MENU_NONE) {
            game.game_time += dt;
            specter_step(walked, dt);
            survival_update(dt);
        }
        menu_step(&menu, dt);
        carry_lamp(); // after a loss may have moved the player
        light_texture_sync();

        post_begin();
        draw(&shader_interface, game.game_time);
        post_end(fminf(1.0f - game.dark + session_flinch(), 1.0f));
        window_pixel_size(&px_w, &px_h);
        if (menu.open == MENU_NONE) {
            in_hand_draw(walked, dt, px_w, px_h);
            if (!capture_hides_ui()) hud_draw(&game, edit_crosshair(), px_w, px_h);
            if (menu.shutting > 0) screen_shut_draw(&menu, &game, px_w, px_h);
        } else if (!capture_hides_ui()) {
            screen_draw(&menu, &game, px_w, px_h);
        }
        if (capture_frame()) break;
        window_swap();
        sound_step(walked, dt);
        audio_update(&(mix_listener){ camera.position, camera.right }, dt);
    }

    save_game(); // however the player quit
    save_settings();
    audio_stop();
    close_window();
    return 0;
}
