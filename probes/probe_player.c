#include "probe.h"

#define FRAME (1 / 60.0f)
#define FLOOR_Y 20 // the floor's blocks; its top is at FLOOR_Y + 0.5

// What player_noise heard during the last drive, frame by frame as app.c will ask.
static struct { int jumps, lands; float jump_noise, land_noise, fell, loudest; } heard;

static void drive_frames(player_input in, int frames) {
    heard = (typeof(heard)){ 0 };
    for (int i = 0; i < frames; ++i) {
        const vec3s from = player.position;
        player_drive(in, FRAME);
        float walked = hypotf(player.position.x - from.x, player.position.z - from.z);
        float noise = player_noise(&player, walked, 0, FRAME, false);
        heard.loudest = fmaxf(heard.loudest, noise);
        if (player.jumped) { ++heard.jumps; heard.jump_noise = noise; }
        if (player.landed) { ++heard.lands; heard.land_noise = noise; heard.fell = player.fell; }
    }
}

// An empty world with a stone floor, the player standing on it facing +x.
static void reset(void) {
    world_fill(AIR);
    for (int x = 0; x < 64; ++x)
        for (int z = 0; z < 64; ++z) world_write_block(x, FLOOR_Y, z, STONE);
    camera.yaw = 0;
    camera.right = (vec3s){ 0, 0, 1 };
    player_spawn((vec3s){ 10, FLOOR_Y + 0.501f, 10 });
    drive_frames((player_input){ 0 }, 10);
    CHECK(player.on_ground);
    CHECK_INT(heard.lands, 0); // settling at a spawn is no landing
}

static void test_walking(void) {
    reset();
    player_input in = { .forward = 1, .crouch = true };
    float x = player.position.x;
    drive_frames(in, 60);
    CHECK_NEAR(player.crouch, 1, 1e-5);
    CHECK_NEAR(camera.position.y - player.position.y, 1.1f, 1e-4);
    CHECK_NEAR(player.position.x - x, 2.0f, 0.05f);
    CHECK_NEAR(player_noise(&player, 2.0f / 60, 0, FRAME, false), 0, 0);
    CHECK_NEAR(player_noise(&player, 0, 1.5f / 60, FRAME, false), 0, 0);
    CHECK_NEAR(player_noise(&player, 2.0f / 60, 0, FRAME, true), 18, 0);
    in.crouch = false;
    drive_frames(in, 60);
    CHECK_NEAR(camera.position.y - player.position.y, 1.62f, 1e-4);
    CHECK_NEAR(player_noise(&player, 4.5f / 60, 0, FRAME, false), 10, 0);
    CHECK_NEAR(player_noise(&player, 0, 3.0f / 60, FRAME, false), 10, 0);
    CHECK_NEAR(player_noise(&player, 0, 0, FRAME, false), 0, 0); // standing still
    CHECK_NEAR(player_noise(&player, 0.05f * FRAME, 0, FRAME, false), 0, 0); // barely moving
    player.flying = true;
    CHECK_NEAR(player_noise(&player, 4.5f / 60, 0, FRAME, true), 0, 0);
}

// Whether a specter 2 blocks off, with nothing between, hears a noise of this strength.
static specter_mood listener(float noise) {
    specters_clear();
    specter_add((vec3s){ player.position.x + 2, FLOOR_Y + 0.55f, player.position.z }, SPECTER_CALM);
    specters_update(&(specter_frame){ .dt = FRAME, .feet = player.position, .noise = noise });
    return specters.items[0].mood;
}

static void test_jumping(void) {
    for (int crouch = 0; crouch < 2; ++crouch)
        for (int forward = 0; forward < 2; ++forward) {
            reset();
            light_init();
            light_rebuild_all();
            reach_fill((int[3]){ 0, 0, 0 });
            player_input in = { .crouch = crouch };
            drive_frames(in, 30);
            in.forward = (float)forward;
            in.jump = true;
            drive_frames(in, 1);
            CHECK_INT(heard.jumps, 1);
            CHECK_NEAR(heard.jump_noise, crouch ? 0 : 14, 0);
            CHECK_INT(listener(heard.jump_noise), crouch ? SPECTER_CALM : SPECTER_HUNTING);
            in.jump = false;
            drive_frames(in, 60);
            CHECK_INT(heard.lands, 1);
            CHECK_NEAR(heard.fell, 1.45f, 0.05f);
            CHECK_NEAR(heard.land_noise, crouch ? 0 : 14, 0); // back where it started, under 3 blocks
            if (crouch) CHECK_NEAR(heard.loudest, 0, 0);
        }
    // Shift let go or pressed in mid-air: the jump goes by the take-off, the landing by the landing.
    for (int crouch = 0; crouch < 2; ++crouch) {
        reset();
        drive_frames((player_input){ .crouch = crouch }, 30);
        drive_frames((player_input){ .crouch = crouch, .jump = true }, 1);
        CHECK_NEAR(heard.jump_noise, crouch ? 0 : 14, 0);
        drive_frames((player_input){ .crouch = !crouch }, 60);
        CHECK_INT(heard.lands, 1);
        CHECK_NEAR(heard.land_noise, crouch ? 14 : 0, 0);
    }
}

// Lets go of the player `height` blocks above the floor.
static void drop(float height, bool crouch) {
    reset();
    player_input in = { .crouch = crouch };
    drive_frames(in, 30);
    player.position.y += height;
    player.on_ground = false;
    drive_frames(in, 120);
    CHECK_INT(heard.lands, 1);
}

static void test_falling(void) {
    drop(2, true);  CHECK_NEAR(heard.land_noise, 0, 0);
    drop(3, true);  CHECK_NEAR(heard.land_noise, 0, 0);
    drop(4, true);  CHECK_NEAR(heard.land_noise, 14, 0); CHECK_NEAR(heard.fell, 4, 0.01f);
    drop(2, false); CHECK_NEAR(heard.land_noise, 14, 0);
    // walking off a ledge of exactly 3 blocks, at heights where floats round differently
    for (int top = 20; top < 60; ++top) {
        reset();
        world_fill(AIR); // only the ledge and what is under it
        for (int z = 0; z < 64; ++z)
            for (int x = 0; x <= 11; ++x) world_write_block(x, top, z, STONE);
        for (int z = 0; z < 64; ++z)
            for (int x = 12; x < 64; ++x) world_write_block(x, top - 3, z, STONE);
        player_spawn((vec3s){ 10, top + 0.501f, 10 });
        drive_frames((player_input){ .crouch = true }, 10);
        drive_frames((player_input){ .forward = 1, .crouch = true }, 120);
        CHECK_INT(heard.lands, 1);
        CHECK_NEAR(heard.fell, 3, 0.01f);
        CHECK_NEAR(heard.land_noise, 0, 0);
    }
}

static void test_low_ceiling(void) {
    reset();
    for (int x = 0; x < 64; ++x)
        for (int z = 0; z < 64; ++z) world_write_block(x, FLOOR_Y + 3, z, STONE); // 2 blocks up
    vec3s at = player.position;
    drive_frames((player_input){ .crouch = true }, 30);
    drive_frames((player_input){ 0 }, 30);
    CHECK_NEAR(player.crouch, 0, 0);
    CHECK_NEAR(player.position.x, at.x, 0);
    CHECK_NEAR(player.position.y, at.y, 1e-5);
    CHECK_NEAR(player.position.z, at.z, 0);
}

static void update(int frames) { for (int i = 0; i < frames; ++i) player_update(FRAME); }

static void test_crouch_modes(void) {
    bool *shift = (bool *)&SDL_GetKeyboardState(NULL)[SDL_SCANCODE_LSHIFT]; // the stub's own array
    reset();
    // Held.
    *shift = true; player_crouch_pressed(); update(10); CHECK(player.crouched);
    *shift = false; update(1); CHECK(!player.crouched);
    // Toggled: it stays down without the key, and through a menu.
    settings.toggle_crouch = true;
    update(1); CHECK(!player.crouched); // the presses before don't count
    *shift = true; player_crouch_pressed(); update(1); *shift = false; update(10); CHECK(player.crouched);
    menu.open = MENU_PAUSE; update(10); CHECK(player.crouched); menu.open = MENU_NONE;
    *shift = true; player_crouch_pressed(); update(10); CHECK(!player.crouched); *shift = false;
    // A change of mode, a spawn and flying each end it.
    player_crouch_pressed(); settings.toggle_crouch = false; update(1); CHECK(!player.crouched);
    settings.toggle_crouch = true; update(1); CHECK(!player.crouched);
    player_crouch_pressed(); player_spawn(player.position); update(1); CHECK(!player.crouched);
    player.flying = true; player_crouch_pressed(); player.flying = false; update(1); CHECK(!player.crouched);
    settings.toggle_crouch = false;
}

int main(void) {
    test_walking();
    test_jumping();
    test_falling();
    test_low_ceiling();
    test_crouch_modes();
    PROBE_END();
}
