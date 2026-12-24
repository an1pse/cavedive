#include <string.h>
#include "sound.h"
#include "probe.h"

#define DT (1.0f / 60.0f)

static const vec3s eye = { 100, 31, 100 }, ahead = { 1, 0, 0 };

static void air_box(int x0, int y0, int z0, int x1, int y1, int z1) {
    for (int z = z0; z <= z1; ++z) for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) world_write_block(x, y, z, AIR);
}

// A long tunnel along x from 100 in solid rock, the drill in hand, and nothing else.
static void tunnel(void) {
    world_fill(STONE);
    wrld.has_machine = false;
    caches.count = 0;
    game_new(&game);
    game.held = HELD_TOOL;
    specters_clear();
    combat_reset();
    air_box(100, 30, 100, 200, 31, 100);
    light_init();
    light_rebuild_all();
    reach_fill((int[3]){ 0, 0, 0 });
}

static void spawn(float x) { specter_add((vec3s){ x, 29.55f, 100 }, SPECTER_CALM); }

static int aimed(void) { return specter_aimed(eye, ahead, COMBAT_REACH, 0); }

// One frame of the drill held on whatever is aimed at.
static fight_result frame(int at) {
    combat_step(&game, DT);
    return drill_fight(&game, at, true, DT);
}

static fight_result fight(int at, float seconds) {
    fight_result last = FIGHT_NONE;
    for (int i = 0; i < (int)lroundf(seconds / DT); ++i) {
        fight_result r = frame(at);
        if (r == FIGHT_KILLED || r == FIGHT_OVERHEATED) return r;
        last = r;
    }
    return last;
}

static void rest(float seconds) {
    for (int i = 0; i < (int)lroundf(seconds / DT); ++i) combat_step(&game, DT);
}

// A new specter ahead, and the drill held on it until it dies.
static fight_result kill_one(void) {
    specters.count = 0;
    spawn(102.5f);
    return fight(0, 1.6f);
}

static void test_aim(void) {
    tunnel();
    spawn(102.5f);
    CHECK_INT(aimed(), 0);
    specters.items[0].position.x = 103.2f; // its face 2.9 from the eye, for both weapons
    CHECK_INT(aimed(), 0);
    specters.items[0].position.x = 103.4f; // 3.1
    CHECK_INT(aimed(), -1);
    specters.items[0].position.x = 102.5f;
    world_write_block(101, 31, 100, STONE);
    CHECK_INT(aimed(), -1);
    world_write_block(101, 31, 100, AIR);
    spawn(101.5f); // in line: the nearer
    CHECK_INT(aimed(), 1);
    specter_kill(1, BY_LIGHT);
    CHECK_INT(aimed(), 0);
}

static void test_drill(void) {
    tunnel();
    spawn(102.5f);
    CHECK_INT(fight(aimed(), 1.4f), FIGHT_DRILLING);
    CHECK(specters.items[0].mood != SPECTER_DYING);
    CHECK_INT(fight(0, 0.1f), FIGHT_OVERHEATED);
    CHECK_INT(specters.items[0].mood, SPECTER_DYING);
    CHECK_INT(frame(aimed()), FIGHT_NONE); // hot, so once

    for (int longer = 0; longer < 2; ++longer) {
        tunnel();
        spawn(102.5f);
        fight(0, 1.0f);
        CHECK_INT(fight(-1, 0.2f), FIGHT_DRILLING); // a slip within the grace: the fight goes on, its progress standing still
        CHECK_NEAR(combat.progress, 1.0f / 1.5f, 1e-3);
        if (longer) CHECK_INT(fight(-1, 0.2f), FIGHT_NONE);
        fight(0, 0.55f);
        CHECK_INT(specters.items[0].mood == SPECTER_DYING, !longer);
        if (longer) CHECK_INT(fight(0, 1.0f), FIGHT_OVERHEATED);
    }

    tunnel(); // another target, or the button let go, starts over
    spawn(102.5f);
    spawn(101.5f);
    fight(0, 1.0f);
    CHECK_INT(fight(1, 1.0f), FIGHT_DRILLING);
    drill_fight(&game, 1, false, DT);
    CHECK_INT(fight(1, 1.0f), FIGHT_DRILLING);
    combat_cancel_fight(); // a menu, or another item in hand: not even the grace is left
    CHECK_INT(combat.progress == 0, 1);
    CHECK_INT(frame(-1), FIGHT_NONE);
    game.held = HELD_LAMP;
    CHECK_INT(fight(1, 1.0f), FIGHT_NONE);

    CHECK(beam_running(true, true, false, false, FIGHT_DRILLING));
    CHECK(!beam_running(true, true, false, false, FIGHT_NONE));
    CHECK(!beam_running(true, true, true, false, FIGHT_OVERHEATED));
}

static void test_heat(void) {
    for (int tier = 0; tier < TOOL_TIERS; ++tier) {
        tunnel();
        game.tool_tier = tier;
        for (int i = 0; i < tier; ++i) CHECK_INT(kill_one(), FIGHT_KILLED);
        CHECK_INT(kill_one(), FIGHT_OVERHEATED);
    }
    tunnel(); // a gap of 21 s starts the streak again
    game.tool_tier = 1;
    CHECK_INT(kill_one(), FIGHT_KILLED);
    rest(21);
    CHECK_INT(kill_one(), FIGHT_KILLED);
    rest(19 - 1.5f);
    CHECK_INT(kill_one(), FIGHT_OVERHEATED);

    specters.count = 0;
    spawn(102.5f);
    CHECK_INT(fight(0, 19.9f), FIGHT_NONE);
    CHECK(combat.hot > 0);
    CHECK_INT(fight(0, 2.0f), FIGHT_KILLED); // and the streak starts from zero

    CHECK_INT(kill_one(), FIGHT_OVERHEATED);
    game.tool_tier = 2;
    combat_step(&game, DT);
    CHECK_NEAR(combat.hot, 0, 0);
    CHECK_INT(combat.streak, 0);
}

static void test_call(void) {
    for (int blade = 0; blade < 2; ++blade) {
        tunnel();
        spawn(102);
        spawn(122);
        spawn(132);
        if (blade) CHECK(blade_strike(&game, 0) >= 0);
        else CHECK_INT(fight(0, 1.6f), FIGHT_OVERHEATED);
        CHECK_INT(specters.items[1].mood, blade ? SPECTER_CALM : SPECTER_CALLED);
        CHECK_INT(specters.items[2].mood, SPECTER_CALM);
    }
}

static void test_blade(void) {
    tunnel();
    spawn(102.5f);
    game.stake = 50;
    game.carried = game_capacity(&game) - 1;
    CHECK_INT(blade_strike(&game, aimed()), 1);
    CHECK_INT(game.carried, game_capacity(&game));
    CHECK_INT(game.specters_left, SPECTERS_WILD - 1);
    spawn(101.5f);
    CHECK_INT(blade_strike(&game, 1), -1); // still swinging
    CHECK_INT(specters.items[1].mood, SPECTER_CALM);
    rest(0.4f);
    CHECK_INT(blade_strike(&game, -1), -1);
    CHECK(combat.swing > 0);
    rest(0.4f);
    CHECK_INT(blade_strike(&game, 1), 0); // a full pack
}

// The player of these tests stands at x 100 in the tunnel.
static const vec3s stand = { 100, 29.501f, 100 };

// One frame as the game has it: the drill held on the first specter, the aim following it, and then the specters.
static int hits;
static fight_result drill_frame(bool held, float noise, float dt) {
    const vec3s from = { stand.x, stand.y + 1.62f, stand.z };
    const vec3s to = glms_vec3_add(specters.items[0].position, (vec3s){ 0, SPECTER_HEIGHT / 2, 0 });
    const int at = specter_aimed(from, glms_vec3_normalize(glms_vec3_sub(to, from)), COMBAT_REACH, combat.target);
    combat_step(&game, dt);
    fight_result r = drill_fight(&game, at, held, dt);
    hits += specters_update(&(specter_frame){ .dt = dt, .feet = stand, .noise = noise, .drilled = combat_drilled() });
    return r;
}

static void drill_for(float seconds, float dt) {
    for (int i = 0; i < (int)lroundf(seconds / dt); ++i) drill_frame(true, 18, dt);
}

// When the drill kills and when the specter first hits, 0 for never, from this far between centres.
static void race(float away, float *killed, float *hit) {
    tunnel();
    spawn(100 + away);
    hits = 0;
    *killed = *hit = 0;
    for (int i = 1; i <= 3 * 60 && !*killed; ++i) {
        if (drill_frame(true, 18, DT) == FIGHT_OVERHEATED) *killed = i * DT;
        if (hits && !*hit) *hit = i * DT;
    }
}

static void test_drilled(void) {
    for (int fast = 0; fast < 2; ++fast) {
        tunnel();
        spawn(103);
        drill_for(0.8f, fast ? 1.0f / 120 : 1.0f / 30);
        CHECK_NEAR(specters.items[0].position.x, 101.8f, 0.01); // 1.5 blocks a second
    }

    for (int held = 0; held < 2; ++held) { // let go, or slipped off, it goes at full speed again
        tunnel();
        spawn(103);
        drill_for(0.2f, DT);
        float x = specters.items[0].position.x;
        drill_fight(&game, -1, held, DT);
        specters_update(&(specter_frame){ .dt = DT, .feet = stand, .noise = 18, .drilled = combat_drilled() });
        CHECK_NEAR(x - specters.items[0].position.x, 4.9f * DT, 1e-4);
    }

    tunnel(); // in a lamp's light, where it goes at 2.94, the drill's 1.5 still counts
    world_write_block(104, 30, 100, LAMP);
    light_rebuild_all();
    spawn(103);
    drill_for(0.5f, DT);
    CHECK_NEAR(specters.items[0].position.x, 102.25f, 0.01);

    // From the edge of the reach it dies just before it would hit; any nearer and it hits first.
    const float away[] = { 3.2f, 3.0f, 2.5f, 2.0f, 1.5f };
    for (int i = 0; i < 5; ++i) {
        float killed, hit;
        race(away[i], &killed, &hit);
        printf("from %.2f: killed at %.3f s, hit at %.3f s\n", away[i], killed, hit);
        CHECK_NEAR(killed, 1.5f, 1e-4);
        CHECK_INT(hit == 0, i == 0);
    }
}

// The beam makes no noise: to a player who keeps still, a specter dies under it without ever hunting. Its death does call.
static void test_silent_beam(void) {
    tunnel();
    spawn(102.5f);
    spawn(115);
    specters.items[0].pause = specters.items[1].pause = 5; // or they may drift out of reach
    player_state p = { .on_ground = true, .crouched = true };
    const float noise = player_noise(&p, 0, 0, DT);
    CHECK_NEAR(noise, 0, 0);
    hits = 0;
    fight_result r = FIGHT_NONE;
    for (int i = 0; i < 2 * 60 && r != FIGHT_OVERHEATED; ++i) {
        CHECK_INT(specters.items[0].mood, SPECTER_CALM);
        CHECK_INT(specters.items[1].mood, SPECTER_CALM);
        r = drill_frame(true, noise, DT);
    }
    CHECK_INT(r, FIGHT_OVERHEATED);
    CHECK_INT(hits, 0);
    CHECK_INT(specters.items[0].mood, SPECTER_DYING);
    CHECK_INT(specters.items[1].mood, SPECTER_CALLED);
}

// The drill held, the look level down the tunnel.
static fight_result level_frame(void) {
    const vec3s from = { stand.x, stand.y + 1.62f, stand.z };
    combat_step(&game, DT);
    fight_result r = drill_fight(&game, specter_aimed(from, ahead, COMBAT_REACH, combat.target), true, DT);
    hits += specters_update(&(specter_frame){ .dt = DT, .feet = stand, .noise = 18, .drilled = combat_drilled() });
    return r;
}

static void test_two(void) {
    for (int gap = 1; gap <= 3; ++gap)
        for (int order = 0; order < 2; ++order) { // the nearer first in the list, or second
            tunnel();
            game.tool_tier = 1; // overheats with the second kill
            spawn(103.0f + (order ? gap : 0));
            spawn(103.0f + (order ? 0 : gap));
            int kills = 0;
            for (int i = 0; i < 6 * 60 && kills < 2; ++i) {
                fight_result r = level_frame();
                kills += r == FIGHT_KILLED || r == FIGHT_OVERHEATED;
            }
            CHECK_INT(kills, 2);
        }

    // The one not drilled comes at full speed, and hits while the other is the target.
    tunnel();
    spawn(103);
    hits = 0;
    for (int i = 0; i < 6; ++i) level_frame();
    const int first = combat.target;
    spawn(101);
    for (int i = 0; i < 60; ++i) level_frame();
    CHECK_INT(combat.target, first);
    CHECK_INT(hits, 1);

    tunnel(); // the look moves off the first and onto the second
    air_box(100, 30, 101, 110, 31, 104);
    spawn(103);
    specter_add((vec3s){ 100, 29.55f, 103 }, SPECTER_CALM);
    const vec3s from = { 100, 31, 100 }, aside = { 0, 0, 1 };
    for (int i = 0; i < 30; ++i) frame(specter_aimed(from, ahead, COMBAT_REACH, combat.target));
    CHECK_INT(combat.target, (int)specters.items[0].seed);
    for (int i = 0; i < 30; ++i) frame(specter_aimed(from, aside, COMBAT_REACH, combat.target));
    CHECK_INT(combat.target, (int)specters.items[1].seed);
    CHECK_NEAR(combat.progress, 0.5f / 1.5f, 1e-3);
}

// Review focus 5.
static void test_last_one(void) {
    world_generate(WORLD_SEED);
    caches.count = 0;
    light_init();
    light_rebuild_all();
    game_new(&game);
    game.stake = 30;
    game.specters_left = 1;
    specters_clear();
    combat_reset();
    const vec3s spawn_at = world_spawn_point();
    int at[3];
    CHECK(cache_drop(block_coord(spawn_at.x), block_coord(spawn_at.y + 0.5f), block_coord(spawn_at.z), 3, at));
    spawn(102.5f);
    for (int i = 0; i < 2; ++i) {
        specter *s = specter_add((vec3s){ 120.0f + i, 29.55f, 100 }, SPECTER_HUNTING);
        s->wild = false;
        memcpy(s->home, at, sizeof s->home);
    }
    CHECK_INT(blade_strike(&game, 0), 2);
    CHECK_INT(game.carried, 2);
    CHECK_INT(game.specters_left, 0);
    for (size_t i = 0; i < specters.count; ++i) CHECK_INT(specters.items[i].mood, SPECTER_DYING);
    CHECK_INT(caches.items[0].specters, 0);

    const char *path = "probe_combat_save.bin";
    vec3s feet;
    float yaw, pitch;
    CHECK(save_write(path, spawn_at, 0, 0));
    CHECK(save_read(path, &feet, &yaw, &pitch));
    remove(path);
    CHECK_INT(game.specters_left, 0);
    specters_reset(9, spawn_at);
    for (int i = 0; i < 600; ++i) {
        game.game_time += 1;
        specters_update(&(specter_frame){ .dt = 0.1f, .feet = { spawn_at.x + 60, spawn_at.y, spawn_at.z } });
    }
    CHECK_INT(specters.count, 0);
}

int main(void) {
    test_aim();
    test_drill();
    test_heat();
    test_call();
    test_blade();
    test_drilled();
    test_silent_beam();
    test_two();
    test_last_one();
    PROBE_END();
}
