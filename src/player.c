#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "vixx.h"

#define PLAYER_HEIGHT  1.8f
#define EYE_HEIGHT     1.62f
#define WALK_SPEED     4.5f
#define CLIMB_SPEED    3.0f
#define FLY_SPEED      10.0f
#define GRAVITY        28.0f
#define JUMP_SPEED     9.0f   // apex about 1.45 blocks
#define TERMINAL_SPEED 50.0f
#define STEP_RATE      240.0f // physics sub-steps per second
#define SKIN           0.001f // gap kept between the player and a block face
#define CROUCH_SPEED   2.0f
#define CROUCH_CLIMB   1.5f
#define CROUCH_EYE     1.1f
#define CROUCH_TIME    0.12f  // seconds for the eye to go all the way down or up
#define QUIET_FALL     3.0f   // a crouched landing from no higher than this is silent
#define LANDING_MIN    0.1f   // a smaller drop is the player settling, not landing
#define MOVE_HEARD     0.1f   // blocks/s: slower than this makes no noise

player_state player = {0};

// Block indices whose unit cube overlaps the open interval (lo, hi).
static void block_range(float lo, float hi, int *first, int *last) {
    *first = block_coord(lo);
    *last  = (int)ceilf(hi + 0.5f) - 1;
}

static void player_bounds(float lo[3], float hi[3]) {
    vec3s p = player.position;
    lo[0] = p.x - PLAYER_HALF_WIDTH; lo[1] = p.y;          lo[2] = p.z - PLAYER_HALF_WIDTH;
    hi[0] = p.x + PLAYER_HALF_WIDTH; hi[1] = p.y + PLAYER_HEIGHT; hi[2] = p.z + PLAYER_HALF_WIDTH;
}

static bool solid_in_box(const float lo[3], const float hi[3]) {
    int first[3], last[3];
    for (int i = 0; i < 3; ++i) block_range(lo[i], hi[i], &first[i], &last[i]);
    for (int x = first[0]; x <= last[0]; ++x)
        for (int y = first[1]; y <= last[1]; ++y)
            for (int z = first[2]; z <= last[2]; ++z)
                if (world_blocks_player(x, y, z)) return true;
    return false;
}

// Standing means a solid block within two skins below the feet.
static bool standing(void) {
    float lo[3], hi[3];
    player_bounds(lo, hi);
    hi[1] = lo[1];
    lo[1] -= 2.0f * SKIN;
    return solid_in_box(lo, hi);
}

// Feet on a ladder's top count, by the same two skins as standing. So the top holds the player level with the ledge,
// instead of dropping them back into the cell over and over.
extern bool player_on_ladder(void) {
    float lo[3], hi[3];
    int first[3], last[3];
    player_bounds(lo, hi);
    lo[1] -= 2.0f * SKIN;
    for (int i = 0; i < 3; ++i) block_range(lo[i], hi[i], &first[i], &last[i]);
    for (int x = first[0]; x <= last[0]; ++x)
        for (int y = first[1]; y <= last[1]; ++y)
            for (int z = first[2]; z <= last[2]; ++z)
                if (block_is_wall_ladder(world_get_block(x, y, z))) return true;
    return false;
}

static bool ladder_holds(void) {
    return !player.flying && !player.jumped_off && player_on_ladder();
}

static void sync_camera(void) {
    const float eye = EYE_HEIGHT - (EYE_HEIGHT - CROUCH_EYE) * player.crouch;
    camera.position = glms_vec3_add(player.position, (vec3s){ 0.0f, eye, 0.0f });
}

// Moves along one axis, then backs out of the first solid block the move ran into.
static void move_axis(int axis, float delta) {
    if (delta == 0.0f) return;
    player.position.raw[axis] += delta;

    float lo[3], hi[3];
    int first[3], last[3];
    player_bounds(lo, hi);
    for (int i = 0; i < 3; ++i) block_range(lo[i], hi[i], &first[i], &last[i]);

    int limit = delta > 0.0f ? INT_MAX : INT_MIN;
    for (int x = first[0]; x <= last[0]; ++x)
        for (int y = first[1]; y <= last[1]; ++y)
            for (int z = first[2]; z <= last[2]; ++z) {
                if (!world_blocks_player(x, y, z)) continue;
                int c = axis == 0 ? x : axis == 1 ? y : z;
                limit = delta > 0.0f ? (c < limit ? c : limit) : (c > limit ? c : limit);
            }
    if (limit == INT_MAX || limit == INT_MIN) return;

    float below = axis == 1 ? 0.0f : PLAYER_HALF_WIDTH;   // extent from position toward -axis
    float above = axis == 1 ? PLAYER_HEIGHT : PLAYER_HALF_WIDTH; // extent from position toward +axis
    if (delta > 0.0f) {
        player.position.raw[axis] = limit - 0.5f - above - SKIN;
    } else {
        player.position.raw[axis] = limit + 0.5f + below + SKIN;
    }
    player.velocity.raw[axis] = 0.0f;
}

// climb, from -1 to 1, is how fast to go up a ladder that holds the player.
static void simulate(float dt, float climb) {
    dt = fminf(dt, 0.1f);
    int steps = (int)ceilf(dt * STEP_RATE);
    if (steps < 1) steps = 1;
    float h = dt / steps;

    for (int s = 0; s < steps; ++s) {
        const bool climbing = ladder_holds();
        if (climbing)
            player.velocity.y = climb * (player.crouched ? CROUCH_CLIMB : CLIMB_SPEED);
        else if (!player.flying && !(player.on_ground && player.velocity.y <= 0.0f))
            player.velocity.y = fmaxf(player.velocity.y - GRAVITY * h, -TERMINAL_SPEED);
        if (player.on_ground && player.velocity.y < 0.0f)
            player.velocity.y = 0.0f;
        move_axis(1, player.velocity.y * h);
        if (climbing && climb > 0.0f && !player_on_ladder()) { // past the top: rest on it
            player.position.y = block_coord(player.position.y) - 0.5f + SKIN;
            player.velocity.y = 0.0f;
        }
        move_axis(0, player.velocity.x * h);
        move_axis(2, player.velocity.z * h);
        const bool was_on_ground = player.on_ground;
        player.on_ground = !player.flying && standing();
        if (player.on_ground && !was_on_ground && player.peak - player.position.y > LANDING_MIN) {
            player.landed = true;
            player.fell = player.peak - player.position.y;
        }
        player.peak = player.on_ground || player.flying || ladder_holds() ? player.position.y
                                                                          : fmaxf(player.peak, player.position.y);
        if (player.velocity.y <= 0.0f || !player_on_ladder()) player.jumped_off = false;
    }
    sync_camera();
}

extern void player_physics(float dt) { simulate(dt, 0.0f); }

extern void player_drive(player_input in, float dt) {
    const bool held = ladder_holds();
    player.jumped = player.landed = false;
    player.crouched = in.crouch;
    const float step = dt / CROUCH_TIME;
    player.crouch = in.crouch ? fminf(player.crouch + step, 1.0f) : fmaxf(player.crouch - step, 0.0f);
    if (in.jump && (player.on_ground || held)) {
        player.jumped = true;
        player.velocity.y = JUMP_SPEED;
        player.jumped_off = held;
    }
    // Backing down a ladder must not also walk the player out of its cells.
    const float walk = ladder_holds() && !player.on_ground && in.forward < 0.0f ? 0.0f : in.forward;
    vec3s heading = { cosf(to_radian(camera.yaw)), 0.0f, sinf(to_radian(camera.yaw)) };
    vec3s wish = glms_vec3_add(glms_vec3_scale(heading, walk), glms_vec3_scale(camera.right, in.strafe));
    wish = glms_vec3_scale(glms_vec3_normalize(wish), player.crouched ? CROUCH_SPEED : WALK_SPEED);
    player.velocity.x = wish.x;
    player.velocity.z = wish.z;
    simulate(dt, in.forward);
}

// From the key's event, not from its state, so that a tap shorter than a frame counts.
extern void player_crouch_pressed(void) {
    if (settings.toggle_crouch && !player.flying) player.crouch_on = !player.crouch_on;
}

extern void player_update(float dt) {
    if (!settings.toggle_crouch) player.crouch_on = false;
    static const bool no_keys[SDL_SCANCODE_COUNT];
    static bool jump_ready = true;
    bool in_menu = menu.open != MENU_NONE;
    const bool *key = in_menu ? no_keys : SDL_GetKeyboardState(NULL);
    // Space also selects menu items, so the press that closed a menu must not become a jump.
    if (in_menu) jump_ready = false;
    else if (!key[SDL_SCANCODE_SPACE]) jump_ready = true;

    float forward = (float)key[SDL_SCANCODE_W] - key[SDL_SCANCODE_S];
    float strafe  = (float)key[SDL_SCANCODE_D] - key[SDL_SCANCODE_A];

    if (player.flying) {
        float lift = (float)key[SDL_SCANCODE_SPACE] - key[SDL_SCANCODE_LCTRL];
        vec3s wish = glms_vec3_add(glms_vec3_scale(camera.front, forward), glms_vec3_scale(camera.right, strafe));
        wish = glms_vec3_add(wish, (vec3s){ 0.0f, lift, 0.0f });
        player.velocity = glms_vec3_scale(glms_vec3_normalize(wish), FLY_SPEED);
        player_physics(dt);
    } else {
        const bool jump = key[SDL_SCANCODE_SPACE] && jump_ready;
        // Jumping again at every catch would climb faster than CLIMB_SPEED, so off a ladder each jump takes a new press.
        if (jump && ladder_holds()) jump_ready = false;
        player_drive((player_input){ forward, strafe, jump, player.crouch_on || (!settings.toggle_crouch && key[SDL_SCANCODE_LSHIFT]) }, dt);
    }
}

extern float player_noise(const player_state *p, float walked, float climbed, float dt, bool drilling) {
    if (p->flying) return 0.0f;
    if (drilling) return NOISE_DRILL;
    // Two skins of slack, so that float rounding doesn't make a drop of exactly QUIET_FALL heard.
    if ((p->jumped && !p->crouched) || (p->landed && !(p->crouched && p->fell <= QUIET_FALL + 2.0f * SKIN))) return NOISE_JUMP;
    const float moving = MOVE_HEARD * dt;
    return !p->crouched && (walked > moving || climbed > moving) ? NOISE_WALK : 0.0f;
}

extern void player_spawn(vec3s feet) {
    player = (player_state){ .position = feet };
    sync_camera();
}

// Places the eye at a camera position, flying, for scripted captures.
extern void player_place_eye(vec3s eye) {
    player = (player_state){ .position = glms_vec3_sub(eye, (vec3s){ 0.0f, EYE_HEIGHT, 0.0f }), .flying = true };
    sync_camera();
}

extern bool player_overlaps_block(int x, int y, int z) {
    float lo[3], hi[3];
    int first[3], last[3];
    player_bounds(lo, hi);
    for (int i = 0; i < 3; ++i) block_range(lo[i], hi[i], &first[i], &last[i]);
    return x >= first[0] && x <= last[0] && y >= first[1] && y <= last[1] && z >= first[2] && z <= last[2];
}

extern bool debug_enabled(void) {
    const char *value = getenv("CAVEDIVE_DEBUG");
    return value && strcmp(value, "1") == 0;
}

extern void player_toggle_flying(void) {
    if (!debug_enabled()) return;
    player.flying = !player.flying;
    player.crouched = player.crouch_on = false;
    player.crouch = 0.0f;
    player.velocity = (vec3s){ 0 };
}
