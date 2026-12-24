#include "vixx.h"

// Tunable numbers. Tier tables are indexed by tier; cost tables by the tier being bought (tier 1 is entry 0).
static const int TOOL_COST[TOOL_TIERS - 1] = { 400, 1500 };
static const int PACK_COST[PACK_TIERS - 1] = { 200, 700, 1800 };
static const float TOOL_SPEED[TOOL_TIERS] = { 1.0f, 1.6f, 2.4f };
static const int CAPACITY[PACK_TIERS] = { 10, 20, 35, 60 };

#define PLACEABLE_LAMP_COST 40
#define LADDER_COST 60
#define LANTERN_COST 1000
#define BLADE_COST 3000
#define LANTERN_FUEL 300.0f // seconds
// Hundredths of a credit per unit sold, so that every percent of stake raises the price.
#define RATE_BASE 500
#define RATE_PER_STAKE 20 // added per percent owned
#define STAKE_COST_BASE 50
#define STAKE_COST_STEP 10 // added per percent already owned
#define LOSS_FEE_DIVISOR 4 // the machine keeps credits / 4
#define STAKE_PER_BONUS 25 // percent owned for each step of stake_bonus

#define FUEL_DRAIN 1.0f // per second, unclaimed, while the lantern burns
#define DARK_DRAIN (1.0f / 30.0f) // per second, unclaimed with no light of your own
#define DARK_REFILL 0.25f // per second, claimed
#define HIT_DARK 0.25f // of the dark meter, a specter's hit
#define MAX_STEP 0.1f // longest dt survival_step believes
#define MAX_GAME_TIME 1e9f // far beyond any play time, and still safe for the flicker's sines

game_state game;

void game_new(game_state *g) {
    *g = (game_state){ 0 };
    g->lamps = 1;
    g->held = HELD_LAMP;
    g->dark = 1.0f;
    g->specters_left = SPECTERS_WILD;
}

static bool in_table(int tier, int tiers) { return tier >= 0 && tier < tiers; }

// The comparisons are written so that NaN fails them.
bool game_valid(const game_state *g) {
    return in_table(g->tool_tier, TOOL_TIERS) && in_table(g->pack_tier, PACK_TIERS)
        && g->credits >= 0 && g->lamps >= 0 && g->ladders >= 0 && g->beacons >= 0
        && (g->held == HELD_TOOL || (g->held == HELD_LAMP && g->lamps > 0)
            || (g->held == HELD_LADDER && g->ladders > 0)
            || (g->held == HELD_BEACON && g->beacons > 0))
        && g->stake >= 0 && g->stake <= 100 && g->machine_owned == (g->stake == 100)
        && g->carried >= 0 && g->carried <= game_capacity(g)
        && g->fuel >= 0 && g->fuel <= game_fuel_max(g)
        && g->dark >= 0 && g->dark <= 1
        && g->game_time >= 0 && g->game_time <= MAX_GAME_TIME
        && g->specters_left >= 0 && g->specters_left <= SPECTERS_WILD;
}

int econ_rate_hundredths(int stake) { return RATE_BASE + RATE_PER_STAKE * stake; }

int econ_sale_total(const game_state *g) { return g->carried * econ_rate_hundredths(g->stake) / 100; }

int econ_stake_cost(int stake) { return STAKE_COST_BASE + STAKE_COST_STEP * stake; }

int stake_bonus(int stake) { return 1 + stake / STAKE_PER_BONUS; }

int econ_next_cost(econ_kind kind, const game_state *g) {
    switch (kind) {
    case ECON_TOOL: return g->tool_tier < TOOL_TIERS - 1 ? TOOL_COST[g->tool_tier] : -1;
    case ECON_LANTERN: return g->has_lantern ? -1 : LANTERN_COST;
    case ECON_PACK: return g->pack_tier < PACK_TIERS - 1 ? PACK_COST[g->pack_tier] : -1;
    case ECON_LAMP: return PLACEABLE_LAMP_COST;
    case ECON_LADDER: return LADDER_COST;
    case ECON_BEACON: return BEACON_COST;
    case ECON_BLADE: return g->has_blade ? -1 : BLADE_COST;
    case ECON_STAKE: return g->stake < 100 ? econ_stake_cost(g->stake) : -1;
    }
    return -1;
}

// Takes the price of `kind` if it is available and affordable.
static bool pay(game_state *g, econ_kind kind) {
    int cost = econ_next_cost(kind, g);
    if (cost < 0 || g->credits < cost) return false;
    g->credits -= cost;
    return true;
}

bool econ_sell(game_state *g) {
    if (g->carried <= 0) return false;
    g->credits += econ_sale_total(g);
    g->carried = 0;
    return true;
}

bool econ_buy_stake(game_state *g) {
    if (!pay(g, ECON_STAKE)) return false;
    if (++g->stake == 100) g->machine_owned = true;
    return true;
}

bool econ_buy_tool(game_state *g) {
    if (!pay(g, ECON_TOOL)) return false;
    ++g->tool_tier;
    return true;
}

bool econ_buy_lantern(game_state *g) {
    if (!pay(g, ECON_LANTERN)) return false;
    g->has_lantern = true;
    g->fuel = game_fuel_max(g);
    return true;
}

bool econ_buy_pack(game_state *g) {
    if (!pay(g, ECON_PACK)) return false;
    ++g->pack_tier;
    return true;
}

bool econ_buy_lamp(game_state *g) {
    if (!pay(g, ECON_LAMP)) return false;
    ++g->lamps;
    return true;
}

bool econ_buy_ladder(game_state *g) {
    if (!pay(g, ECON_LADDER)) return false;
    ++g->ladders;
    return true;
}

bool econ_buy_beacon(game_state *g) {
    if (!pay(g, ECON_BEACON)) return false;
    ++g->beacons;
    return true;
}

bool econ_buy_blade(game_state *g) {
    if (!pay(g, ECON_BLADE)) return false;
    g->has_blade = true;
    return true;
}

int game_capacity(const game_state *g) { return CAPACITY[g->pack_tier]; }
float game_fuel_max(const game_state *g) { return g->has_lantern ? LANTERN_FUEL : 0; }
float game_tool_speed(const game_state *g) { return TOOL_SPEED[g->tool_tier]; }

static bool lantern_lit(const game_state *g) { return g->has_lantern && g->fuel > 0; }

int game_light_level(const game_state *g) {
    return lantern_lit(g) ? LANTERN_LEVEL : g->held == HELD_LAMP ? HELD_LAMP_LEVEL : 0;
}

bool game_select(game_state *g, held_item h) {
    if (h == HELD_LAMP && g->lamps <= 0) return false;
    if (h == HELD_LADDER && g->ladders <= 0) return false;
    if (h == HELD_BEACON && g->beacons <= 0) return false;
    g->held = h;
    return true;
}

// Tool, lamp, ladder, beacon, tool; an item with no stock is skipped.
void game_toggle_held(game_state *g) {
    for (int i = 1; i < 4; ++i)
        if (game_select(g, (held_item)((g->held + i) % 4))) return;
    g->held = HELD_TOOL;
}

bool game_lifeline(game_state *g) {
    if (g->lamps > 0 || g->credits >= PLACEABLE_LAMP_COST) return false;
    g->lamps = 1;
    return true;
}

void survival_hit(game_state *g) {
    g->dark -= HIT_DARK;
    if (g->dark < 0) g->dark = 0;
}

void survival_step(game_state *g, bool claimed, bool hurt, float dt) {
    if (!(dt > 0)) return;
    if (dt > MAX_STEP) dt = MAX_STEP;
    if (claimed) {
        if (hurt) return;
        g->dark += DARK_REFILL * dt;
        if (g->dark > 1.0f) g->dark = 1.0f;
    } else if (lantern_lit(g)) {
        g->fuel -= FUEL_DRAIN * dt;
        if (g->fuel < 0) g->fuel = 0; // the rest of this step, at most 0.1 s, is ignored
    } else if (game_light_level(g) == 0) {
        g->dark -= DARK_DRAIN * dt;
        if (g->dark < 0) g->dark = 0;
    }
}

float dark_letter_lit(float dark, int letter) { return glm_clamp(dark / HIT_DARK - letter, 0, 1); }

bool survival_lost(const game_state *g) { return g->dark <= 0; }

int game_apply_loss(game_state *g) {
    int dropped = g->carried;
    g->credits -= g->credits / LOSS_FEE_DIVISOR;
    g->carried = 0;
    g->fuel = game_fuel_max(g);
    g->dark = 1.0f;
    if (g->held == HELD_LAMP && g->lamps == 0) g->held = HELD_TOOL; // a ladder or beacon in hand stays
    return dropped;
}
