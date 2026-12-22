// Specters: where they are, what they hear and what they do. Blind: nothing here looks for the player, except to land a hit.
#include <math.h>
#include <string.h>
#include "vixx.h"

#define DRIFT_SPEED 1.0f // blocks/s
#define HUNT_SPEED 4.9f
#define LIGHT_SLOWING 0.6f // of HUNT_SPEED, in claimed light
#define SILENCE_TIME 3.0f // without hearing anything, before a hunter searches
#define SEARCH_TIME 8.0f  // waiting at the spot
#define CALL_STEPS 24     // how far a drill kill is heard; no more than FLOOD_RADIUS
#define NOTICE_RANGE 1.0f // noticed this near, whatever the noise
#define ROCK_HEARING 3.0f // through rock a noise is heard within 1/ROCK_HEARING of it in a straight line
#define BURN_COOLING 0.5f // per second in the dark
#define ROOM_REACH 1.0f   // the machine room destroys a body this near its box
#define HIT_RANGE 1.5f    // between the bodies' centres
#define LUNGE_TIME 0.4f
#define LUNGE_EASE 0.2f   // the lunge falls back over this
#define PUSH_SPEED 2.5f   // away from the drill
#define PUSH_END 5.0f     // between the centres; short of REACH from the eye, so it stays in the drill's reach
#define REST_TIME 1.1f
#define GUARD_RANGE 4.0f
#define SLEEP_RANGE 64.0f
#define ANGER_TIME 0.33f
#define RETURN_TIME 300.0f // of game time
#define RETURN_RETRY 1.0f
#define RETURN_PLAYER_GAP 32.0f
#define ROOM_GAP 24.0f    // wild ones are placed this far from the room
#define PLAYER_GAP 24.0f  // and from the player, at the start; a cache's own too
#define WILD_GAP 24.0f    // and from each other, if SPACING_TRIES find it
#define SPACING_TRIES 200
#define PLACE_TRIES 2000
#define GATHER_STEPS 12   // from the cache
#define GATHER_ROAM 5.0f  // from where it gathered, until it hears something
#define GATHER_EVERY 1.0f
#define ORPHAN_RANGE 48.0f // a cache's own leaves once the cache is gone and the player this far
#define SPACING 0.6f      // they try not to come nearer each other than this
#define PAUSE_CHANCE 0.1f // per cell drifted
#define STRAIGHT_CHANCE 0.75f
#define TRAPPED_WAIT 0.25f // before one with nowhere dark looks again
#define FILLS_PER_FRAME 4
#define MAX_STEP 0.1f     // longest dt believed
#define FOOT 0.45f        // a resting body's foot is this far below its cell's centre
#define PLAYER_CENTRE 0.9f // above the player's feet
#define DEBUG_STEPS 12    // from the player, the debug aid's

specter_list specters;

static struct { float *items; size_t count, capacity; } returns; // game_time at which a wild one comes back
static uint32_t rng = 1, next_seed;
static float gather_wait;
static bool quiet; // none come: captures
static int fills;  // floods filled since the last update, a drill kill's before this one included

static const int sides[6][3] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };

static uint32_t rnd(void) { // xorshift32
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static float chance(void) { return (rnd() >> 8) / 16777216.0f; }

static void cell_copy(int to[3], const int from[3]) { memcpy(to, from, 3 * sizeof *to); }

static vec3s at_cell(const int c[3]) { return (vec3s){ (float)c[0], c[1] - FOOT, (float)c[2] }; }

static void cell_of(vec3s foot, int c[3]) {
    c[0] = block_coord(foot.x);
    c[1] = block_coord(foot.y + FOOT);
    c[2] = block_coord(foot.z);
}

static vec3s centre(const specter *s) { return (vec3s){ s->position.x, s->position.y + SPECTER_HEIGHT / 2, s->position.z }; }

static float apart(vec3s a, vec3s b) { return glms_vec3_distance(a, b); }

static bool lit(const int c[3]) { return territory_claimed(c[0], c[1], c[2]); }

// Whether the whole body fits everywhere on the straight way from a to b: the box around both holds nothing that stops it.
static bool clear(vec3s a, vec3s b) {
    float lo[3], hi[3];
    for (int i = 0; i < 3; ++i) {
        float half = i == 1 ? 0.0f : SPECTER_HALF_WIDTH;
        lo[i] = fminf(a.raw[i], b.raw[i]) - half;
        hi[i] = fmaxf(a.raw[i], b.raw[i]) + (i == 1 ? SPECTER_HEIGHT : half);
    }
    for (int x = block_coord(lo[0]); x <= (int)ceilf(hi[0] + 0.5f) - 1; ++x)
        for (int y = block_coord(lo[1]); y <= (int)ceilf(hi[1] + 0.5f) - 1; ++y)
            for (int z = block_coord(lo[2]); z <= (int)ceilf(hi[2] + 0.5f) - 1; ++z)
                if (world_blocks_player(x, y, z)) return false;
    return true;
}

// flood_to within the frame's limit; NULL if the flood has to wait. Valid only until the next call.
static const flood *ask(const int goal[3]) {
    if (!flood_ready(goal)) {
        if (fills >= FILLS_PER_FRAME) return NULL;
        ++fills;
    }
    return flood_to(goal);
}

// Of the cells in the flood around `from`: the nearest to `toward` in a straight line, or without one the fewest steps to a
// cell that isn't claimed. False if there is none.
static bool best_cell(const flood *f, const int from[3], const int *toward, int out[3]) {
    int best = INT32_MAX;
    for (int dz = -FLOOD_RADIUS; dz <= FLOOD_RADIUS; ++dz)
        for (int dy = -FLOOD_RADIUS; dy <= FLOOD_RADIUS; ++dy)
            for (int dx = -FLOOD_RADIUS; dx <= FLOOD_RADIUS; ++dx) {
                const int c[3] = { from[0] + dx, from[1] + dy, from[2] + dz };
                int score = flood_dist(f, c[0], c[1], c[2]);
                if (score == FLOOD_NONE) continue;
                if (toward) {
                    score = 0;
                    for (int a = 0; a < 3; ++a) score += (c[a] - toward[a]) * (c[a] - toward[a]);
                }
                if (score >= best || (!toward && lit(c))) continue;
                best = score;
                cell_copy(out, c);
            }
    return best != INT32_MAX;
}

// A living one is there already: none is put down nearer than SPACING.
static bool taken(vec3s at) {
    for (size_t i = 0; i < specters.count; ++i)
        if (specters.items[i].mood != SPECTER_DYING && apart(specters.items[i].position, at) < SPACING) return true;
    return false;
}

static bool crowded(const specter *s, vec3s to) {
    for (size_t i = 0; i < specters.count; ++i) {
        const specter *o = &specters.items[i];
        if (o == s || o->mood == SPECTER_DYING) continue;
        float d = apart(o->position, to);
        if (d < SPACING && d < apart(o->position, s->position)) {
            // Of two coming at each other, the earlier in the list goes through.
            if (o < s || apart(o->position, at_cell(o->to)) < 0.01f) return true;
        }
    }
    return false;
}

// Up to `budget` blocks straight toward `aim`, and what is left of it; -1 if another is in the way.
static float glide(specter *s, vec3s aim, float budget) {
    vec3s d = glms_vec3_sub(aim, s->position);
    float far = glms_vec3_norm(d), step = fminf(far, budget);
    vec3s to = far <= budget ? aim : glms_vec3_add(s->position, glms_vec3_scale(d, step / far));
    if (crowded(s, to)) return -1;
    if (fabsf(d.x) + fabsf(d.z) > 1e-3f) s->yaw = atan2f(d.z, d.x) * 180.0f / PI;
    s->position = to;
    return budget - step;
}

// Goes on to the cell it was last making for: what one does whose flood has to wait.
static void go_on(specter *s, float budget) {
    if (clear(s->position, at_cell(s->to))) glide(s, at_cell(s->to), budget);
    else cell_of(s->position, s->to);
}

// Along the flood toward its goal, from centre to centre, cutting a corner where the whole body fits. True once it can get no
// nearer.
static bool follow(specter *s, const flood *f, float budget) {
    for (int leg = 0; leg < 4; ++leg) {
        int at[3], next[3], after[3];
        cell_of(s->position, at);
        cell_copy(s->to, at);
        bool more = flood_next(f, at, next);
        if (more && clear(s->position, at_cell(next))) {
            cell_copy(s->to, next);
            if (flood_next(f, next, after) && clear(s->position, at_cell(after))) cell_copy(s->to, after);
        }
        if (apart(s->position, at_cell(s->to)) < 1e-4f) return !more;
        budget = glide(s, at_cell(s->to), budget);
        if (budget < 0) return true;
        if (budget < 1e-4f) break;
    }
    return false;
}

// Makes for s->goal, or with no way through to it, for the nearest point it can reach. True once there.
static bool chase(specter *s, float budget) {
    int at[3];
    cell_of(s->position, at);
    const flood *f = ask(s->goal);
    if (f && flood_dist(f, at[0], at[1], at[2]) == FLOOD_NONE) {
        if (!s->stopped || s->stop_edits != world_edits.count) {
            f = ask(at);
            if (f) {
                if (!best_cell(f, at, s->goal, s->stop)) cell_copy(s->stop, at);
                s->stopped = true;
                s->stop_edits = world_edits.count;
            }
        }
        f = s->stopped ? ask(s->stop) : NULL;
        if (f && flood_dist(f, at[0], at[1], at[2]) == FLOOD_NONE) { s->stopped = false; f = NULL; }
    }
    if (!f) { go_on(s, budget); return false; }
    return follow(s, f, budget);
}

static void set_goal(specter *s, const int goal[3]) {
    if (!memcmp(s->goal, goal, sizeof s->goal)) return;
    cell_copy(s->goal, goal);
    s->stopped = false;
}

// The next cell of a calm one that is in the dark: a neighbour in the dark, straight on if it can.
static void wander(specter *s, const int at[3]) {
    int open[6][3], n = 0, back = -1, ahead = -1;
    for (int i = 0; i < 6; ++i) {
        const int c[3] = { at[0] + sides[i][0], at[1] + sides[i][1], at[2] + sides[i][2] };
        if (!body_fits(c[0], c[1], c[2]) || lit(c)) continue;
        if (s->posted) {
            vec3s post = at_cell(s->post);
            float d = apart(at_cell(c), post);
            if (d > GATHER_ROAM && d >= apart(s->position, post)) continue;
        }
        if (!memcmp(c, s->from, sizeof c)) back = n;
        if (c[0] - at[0] == at[0] - s->from[0] && c[1] - at[1] == at[1] - s->from[1] && c[2] - at[2] == at[2] - s->from[2]) ahead = n;
        cell_copy(open[n++], c);
    }
    if (!n) { s->pause = 1.0f; return; }
    int pick = ahead;
    if (pick < 0 || chance() >= STRAIGHT_CHANCE) {
        int choices = n - (back >= 0 && n > 1);
        pick = (int)(rnd() % (unsigned)choices);
        if (back >= 0 && n > 1 && pick >= back) ++pick;
    }
    cell_copy(s->from, at);
    cell_copy(s->to, open[pick]);
}

// A calm one: drifts in the dark, and in the light makes for the nearest dark cell.
static void drift(specter *s, float dt) {
    int at[3];
    cell_of(s->position, at);
    if (!clear(s->position, at_cell(s->to))) cell_copy(s->to, at);
    float left = DRIFT_SPEED * dt;
    if (apart(s->position, at_cell(s->to)) < 1e-4f) {
        if (lit(at)) {
            if ((s->retry -= dt) > 0) return;
            const flood *f = ask(at);
            if (!f) return;
            int dark[3];
            if (!best_cell(f, at, NULL, dark)) { s->retry = TRAPPED_WAIT; return; }
            while (flood_dist(f, dark[0], dark[1], dark[2]) > 1) flood_next(f, dark, dark); // back to the first step
            cell_copy(s->from, at);
            cell_copy(s->to, dark);
        } else {
            if (s->pause > 0) { s->pause -= dt; return; }
            wander(s, at);
            if (chance() < PAUSE_CHANCE) s->pause = 1.0f + 2.0f * chance();
        }
    }
    glide(s, at_cell(s->to), left);
}

// With the cells it was heading for put back to where it is.
static void settle(specter *s) {
    cell_of(s->position, s->to);
    cell_copy(s->from, s->to);
}

// A block put where one is pushes it to a cell beside.
static bool unstick(specter *s, float dt) {
    int at[3];
    cell_of(s->position, at);
    if (body_fits(at[0], at[1], at[2])) return false;
    for (int i = 0; i < 6; ++i) {
        const int c[3] = { at[0] + sides[i][0], at[1] + sides[i][1], at[2] + sides[i][2] };
        if (!body_fits(c[0], c[1], c[2])) continue;
        vec3s d = glms_vec3_sub(at_cell(c), s->position);
        float far = glms_vec3_norm(d), step = HUNT_SPEED * dt;
        s->position = far <= step ? at_cell(c) : glms_vec3_add(s->position, glms_vec3_scale(d, step / far));
        cell_copy(s->to, c);
        break;
    }
    return true;
}

static bool by_room(const specter *s) {
    if (!wrld.has_machine) return false;
    for (int i = 0; i < 3; ++i) {
        float half = i == 1 ? 0.0f : SPECTER_HALF_WIDTH, top = i == 1 ? SPECTER_HEIGHT : half;
        if (s->position.raw[i] + top < wrld.room_min[i] - 0.5f - ROOM_REACH) return false;
        if (s->position.raw[i] - half > wrld.room_max[i] + 0.5f + ROOM_REACH) return false;
    }
    return true;
}

static bool in_reach(const specter *s, vec3s player_centre) {
    vec3s from = centre(s), d = glms_vec3_sub(player_centre, from);
    float far = glms_vec3_norm(d);
    return far <= HIT_RANGE && (far < 1e-3f || !world_raycast_solid(from, glms_vec3_scale(d, 1.0f / far), far).hit);
}

// The drill's push: level, away from the player, sliding along what stops it. True if it could hardly move: cornered.
static bool push(specter *s, vec3s player_centre, float dt) {
    vec3s d = glms_vec3_sub(centre(s), player_centre);
    float level = hypotf(d.x, d.z), step = fminf(PUSH_SPEED * dt, sqrtf(fmaxf(PUSH_END * PUSH_END - d.y * d.y, 0.0f)) - level);
    if (step <= 0) return false;
    if (level < 1e-3f) return true; // straight above or below: no way is away
    vec3s from = s->position;
    for (int a = 0; a < 3; a += 2) {
        vec3s to = s->position;
        const float way = d.raw[a] / level * step;
        to.raw[a] += way;
        if (!clear(s->position, to)) { // up to the face it would cross: a gap left would free it in a shorter frame
            const float side = way < 0 ? -1.0f : 1.0f;
            const float face = block_coord(to.raw[a] + side * SPECTER_HALF_WIDTH) - side * 0.5f;
            const float at = face - side * (SPECTER_HALF_WIDTH + 1e-4f);
            to.raw[a] = side * (at - s->position.raw[a]) > 0 ? at : s->position.raw[a];
            if (!clear(s->position, to)) continue;
        }
        if (!crowded(s, to)) s->position = to;
    }
    settle(s);
    return apart(from, s->position) < step / 2;
}

// Sound, and only sound.
static bool hears(const specter *s, const specter_frame *f, const int player_cell[3]) {
    vec3s ear = { f->feet.x, f->feet.y + PLAYER_CENTRE, f->feet.z };
    float d = apart(centre(s), ear);
    if (d <= NOTICE_RANGE || d <= f->noise / ROCK_HEARING) return true;
    if (!(f->noise > 0)) return false;
    const flood *fl = ask(player_cell);
    int at[3];
    cell_of(s->position, at);
    return fl && flood_dist(fl, at[0], at[1], at[2]) <= f->noise;
}

// One living specter's step. True if it hit the player.
static bool live(specter *s, size_t i, const specter_frame *f, float dt, const int player_cell[3]) {
    bool heard = hears(s, f, player_cell);
    if (heard) {
        s->mood = SPECTER_HUNTING;
        set_goal(s, player_cell);
        s->silent = 0;
        s->posted = false;
    } else if (s->mood == SPECTER_HUNTING && (s->silent += dt) >= SILENCE_TIME) {
        s->mood = SPECTER_SEARCHING;
        s->waited = 0;
    }

    vec3s ear = { f->feet.x, f->feet.y + PLAYER_CENTRE, f->feet.z };
    const bool pushed = s->seed == f->drilled;
    bool cornered = false;
    int at[3];
    cell_of(s->position, at);
    if (!unstick(s, dt)) {
        if (pushed) {
            cornered = push(s, ear, dt);
        } else if (s->mood == SPECTER_CALM) {
            drift(s, dt);
        } else if (chase(s, HUNT_SPEED * (lit(at) ? LIGHT_SLOWING : 1.0f) * dt)) {
            if (s->mood == SPECTER_CALLED) {
                s->mood = SPECTER_SEARCHING;
                s->waited = 0;
            } else if (s->mood == SPECTER_SEARCHING && (s->waited += dt) >= SEARCH_TIME) {
                s->mood = SPECTER_CALM;
                settle(s);
            }
        }
    }
    if (heard) // unheard, it faces where it goes
        s->yaw = atan2f(f->feet.z - s->position.z, f->feet.x - s->position.x) * 180.0f / PI;

    if (by_room(s)) { specter_kill(i, BY_ROOM); return false; }
    cell_of(s->position, at);
    s->burn = lit(at) ? s->burn + dt : fmaxf(s->burn - BURN_COOLING * dt, 0.0f);
    if (s->burn >= BURN_TIME - 1e-3f) { // the sum of many steps falls a little short
        s->burn = BURN_TIME;
        specter_kill(i, BY_LIGHT);
        return false;
    }

    const bool held_off = pushed && !cornered; // no lunge starts or goes on
    if (s->lunging && held_off) {
        s->lunging = false;
        s->rest = LUNGE_EASE;
    }
    if (s->rest > 0) {
        s->rest -= dt;
        s->lunge = fmaxf(s->lunge - dt / LUNGE_EASE, 0.0f);
    }
    if (s->lunging) {
        s->swing += dt;
        s->lunge = fminf(s->swing / LUNGE_TIME, 1.0f);
        if (s->swing < LUNGE_TIME - 1e-3f) return false;
        s->lunging = false;
        s->rest = REST_TIME - 1e-3f;
        return in_reach(s, ear);
    }
    if (s->mood == SPECTER_HUNTING && s->rest <= 0 && !held_off && in_reach(s, ear)) {
        s->lunging = true;
        s->swing = 0;
    }
    return false;
}

static specter *add(vec3s at, specter_mood mood) {
    specter s = { .position = at, .mood = mood, .wild = true, .seed = ++next_seed };
    cell_of(at, s.to);
    cell_copy(s.from, s.to);
    cell_copy(s.goal, s.to);
    nob_da_append(&specters, s);
    return &specters.items[specters.count - 1];
}

extern specter *specter_add(vec3s at, specter_mood mood) { return add(at, mood); }

extern bool specter_debug_place(vec3s feet, vec3s front) {
    ivec3s p = block_containing((vec3s){ feet.x, feet.y + 0.5f, feet.z });
    const flood *f = flood_to((int[3]){ p.x, p.y, p.z });
    vec3s best_at;
    float best = -INFINITY;
    for (int dz = -DEBUG_STEPS; dz <= DEBUG_STEPS; ++dz)
        for (int dy = -DEBUG_STEPS; dy <= DEBUG_STEPS; ++dy)
            for (int dx = -DEBUG_STEPS; dx <= DEBUG_STEPS; ++dx) {
                const int c[3] = { p.x + dx, p.y + dy, p.z + dz };
                if (flood_dist(f, c[0], c[1], c[2]) != DEBUG_STEPS || lit(c) || taken(at_cell(c))) continue;
                float ahead = glms_vec3_dot(glms_vec3_normalize(glms_vec3_sub(at_cell(c), feet)), front);
                if (ahead > best) { best = ahead; best_at = at_cell(c); }
            }
    if (best == -INFINITY) return false;
    add(best_at, SPECTER_CALM)->wild = false; // no cache is at its home, so it counts for nothing
    return true;
}

static bool near_room(vec3s p, float gap) {
    if (!wrld.has_machine) return false;
    vec3s q = p;
    for (int i = 0; i < 3; ++i) q.raw[i] = fminf(fmaxf(p.raw[i], wrld.room_min[i] - 0.5f), wrld.room_max[i] + 0.5f);
    return apart(p, q) < gap;
}

// A wild one in the dark, in a tunnel joined to the machine room. False if PLACE_TRIES find no cell.
static bool place_wild(vec3s player_feet, float player_gap) {
    int spaced = 0;
    for (int tries = 0; tries < PLACE_TRIES; ++tries) {
        int c[3];
        if (!reach_pick(rnd(), c)) return false;
        vec3s p = at_cell(c);
        if (!body_fits(c[0], c[1], c[2]) || lit(c) || near_room(p, ROOM_GAP) || apart(p, player_feet) < player_gap) continue;
        bool near = false;
        for (size_t i = 0; i < specters.count && spaced < SPACING_TRIES; ++i)
            near |= specters.items[i].wild && apart(p, specters.items[i].position) < WILD_GAP;
        if (near) { ++spaced; continue; }
        add(p, SPECTER_CALM)->yaw = 360.0f * chance();
        return true;
    }
    return false;
}

static mineral_cache *cache_at(const int at[3]) {
    for (size_t i = 0; i < caches.count; ++i)
        if (!memcmp(caches.items[i].pos, at, sizeof caches.items[i].pos)) return &caches.items[i];
    return NULL;
}

// Each cache's own, in the nearest dark cells, made while the player is away.
static void gather(vec3s player_feet) {
    for (size_t k = 0; k < caches.count; ++k) {
        const mineral_cache *c = &caches.items[k];
        vec3s cache = { (float)c->pos[0], (float)c->pos[1], (float)c->pos[2] };
        int missing = c->specters;
        for (size_t i = 0; i < specters.count; ++i) {
            const specter *s = &specters.items[i];
            missing -= !s->wild && s->mood != SPECTER_DYING && !memcmp(s->home, c->pos, sizeof s->home);
        }
        if (missing <= 0 || apart(cache, player_feet) < PLAYER_GAP) continue;
        const flood *f = ask(c->pos);
        if (!f) return;
        const int r = GATHER_STEPS + 2; // and the 2 that a flood's goal may move
        while (missing--) {
            int best = GATHER_STEPS + 1, cell[3];
            for (int dz = -r; dz <= r; ++dz)
                for (int dy = -r; dy <= r; ++dy)
                    for (int dx = -r; dx <= r; ++dx) {
                        const int at[3] = { c->pos[0] + dx, c->pos[1] + dy, c->pos[2] + dz };
                        int d = flood_dist(f, at[0], at[1], at[2]);
                        if (d >= best || lit(at) || apart(at_cell(at), player_feet) < PLAYER_GAP) continue;
                        if (taken(at_cell(at))) continue;
                        best = d;
                        cell_copy(cell, at);
                    }
            if (best > GATHER_STEPS) break;
            specter *s = add(at_cell(cell), SPECTER_CALM);
            s->wild = false;
            s->posted = true;
            cell_copy(s->home, c->pos);
            cell_copy(s->post, cell);
        }
    }
}

// Takes away those that are done dying, and a cache's own left behind.
static void sweep(vec3s player_feet) {
    for (size_t i = specters.count; i-- > 0;) {
        const specter *s = &specters.items[i];
        if (s->held) continue;
        bool done = s->mood == SPECTER_DYING ? s->dying >= (s->burn >= BURN_TIME ? BURNT_SHOWN : DYING_SHOWN)
                  : !s->wild && s->mood == SPECTER_CALM && !cache_at(s->home) && apart(s->position, player_feet) >= ORPHAN_RANGE;
        if (done) specters.items[i] = specters.items[--specters.count];
    }
}

extern int specters_update(const specter_frame *f) {
    float dt = fminf(f->dt, MAX_STEP);
    if (!(dt > 0)) return 0;
    sweep(f->feet);
    int player_cell[3];
    ivec3s pc = block_containing((vec3s){ f->feet.x, f->feet.y + 0.5f, f->feet.z });
    player_cell[0] = pc.x; player_cell[1] = pc.y; player_cell[2] = pc.z;

    int hits = 0;
    for (size_t i = 0; i < specters.count; ++i) {
        specter *s = &specters.items[i];
        if (s->held) continue;
        if (s->mood == SPECTER_DYING) { s->dying += dt; continue; }
        float want = s->mood == SPECTER_CALM ? 0.0f : 1.0f;
        s->anger += fminf(fmaxf(want - s->anger, -dt / ANGER_TIME), dt / ANGER_TIME);
        if (apart(s->position, f->feet) > SLEEP_RANGE) continue;
        hits |= live(s, i, f, dt, player_cell);
    }

    if (quiet) { fills = 0; return hits; }
    for (size_t i = returns.count; i-- > 0;) {
        if (game.game_time < returns.items[i]) continue;
        if (place_wild(f->feet, RETURN_PLAYER_GAP)) returns.items[i] = returns.items[--returns.count];
        else returns.items[i] = game.game_time + RETURN_RETRY;
    }
    if (game.specters_left > 0 && (gather_wait -= dt) <= 0) {
        gather_wait = GATHER_EVERY;
        gather(f->feet);
    }
    fills = 0;
    return hits;
}

extern void specters_clear(void) {
    specters.count = 0;
    returns.count = 0;
    fills = 0;
    next_seed = 0; // a capture's looks the same however many came before it
    quiet = true;
}

extern void specters_reset(uint32_t seed, vec3s player_feet) {
    specters_clear();
    quiet = false;
    gather_wait = 0;
    rng = seed ? seed : 1;
    vec3s spawn = world_spawn_point();
    ivec3s from = block_containing((vec3s){ spawn.x, spawn.y + 0.5f, spawn.z });
    reach_fill((int[3]){ from.x, from.y, from.z });
    for (int i = 0; i < game.specters_left; ++i)
        if (!place_wild(player_feet, PLAYER_GAP)) nob_da_append(&returns, game.game_time + RETURN_RETRY);
}

static void die(specter *s) {
    s->mood = SPECTER_DYING; // keeps its lunge, so that it dies in the pose it had; a dying one never strikes
    s->dying = 0;
    s->lunging = false;
}

extern void specter_kill(size_t i, specter_end by) {
    if (i >= specters.count || specters.items[i].mood == SPECTER_DYING) return;
    specter *s = &specters.items[i];
    die(s);
    if (!s->wild) {
        mineral_cache *c = cache_at(s->home);
        if (c && c->specters > 0) --c->specters;
    } else if (by == BY_BLADE) {
        if (game.specters_left > 0 && --game.specters_left == 0) { // the cave is clear
            for (size_t k = 0; k < specters.count; ++k)
                if (specters.items[k].mood != SPECTER_DYING) die(&specters.items[k]);
            for (size_t k = 0; k < caches.count; ++k) caches.items[k].specters = 0;
            returns.count = 0;
        }
    } else if (game.specters_left > 0) {
        nob_da_append(&returns, game.game_time + RETURN_TIME);
    }
    if (by != BY_DRILL) return;
    int spot[3];
    cell_of(s->position, spot);
    if (!flood_ready(spot)) ++fills; // never waits, so that the call is made here and now; the next update fills one fewer
    const flood *f = flood_to(spot);
    for (size_t k = 0; k < specters.count; ++k) {
        specter *o = &specters.items[k];
        int at[3];
        cell_of(o->position, at);
        if (o->mood == SPECTER_DYING || flood_dist(f, at[0], at[1], at[2]) > CALL_STEPS) continue;
        o->mood = SPECTER_CALLED;
        o->posted = false;
        set_goal(o, spot);
    }
}

extern void specters_calm(void) {
    for (size_t i = 0; i < specters.count; ++i) {
        specter *s = &specters.items[i];
        if (s->mood == SPECTER_DYING) continue;
        s->mood = SPECTER_CALM;
        s->lunge = 0;
        s->lunging = false;
        s->rest = 0;
        settle(s);
    }
}

extern bool specters_guard(int x, int y, int z) {
    vec3s block = { (float)x, (float)y, (float)z };
    for (size_t i = 0; i < specters.count; ++i)
        if (specters.items[i].mood != SPECTER_DYING && apart(centre(&specters.items[i]), block) <= GUARD_RANGE) return true;
    return false;
}
