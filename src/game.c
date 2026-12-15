#include "vixx.h"

// Tunable numbers. Tier tables are indexed by tier; cost tables by the tier being bought (tier 1 is entry 0).
#define TOOL_TIERS 3
#define LAMP_TIERS 4
#define PACK_TIERS 4
static const int TOOL_COST[TOOL_TIERS - 1] = { 400, 1500 };
static const int LAMP_COST[LAMP_TIERS - 1] = { 250, 800, 2000 };
static const int PACK_COST[PACK_TIERS - 1] = { 200, 700, 1800 };
static const float TOOL_SPEED[TOOL_TIERS] = { 1.0f, 1.6f, 2.4f };
static const float FUEL_MAX[LAMP_TIERS] = { 120, 180, 270, 400 }; // seconds
static const int LAMP_LEVEL_BY_TIER[LAMP_TIERS] = { 7, 9, 11, 13 };
static const int CAPACITY[PACK_TIERS] = { 10, 20, 35, 60 };

#define PLACEABLE_LAMP_COST 40
// Hundredths of a credit per unit sold, so that every percent of stake raises the price.
#define RATE_BASE 500
#define RATE_PER_STAKE 20 // added per percent owned
#define STAKE_COST_BASE 50
#define STAKE_COST_STEP 10 // added per percent already owned
#define LOSS_FEE_DIVISOR 4 // the machine keeps credits / 4

#define FUEL_DRAIN 1.0f // per second, unclaimed
#define DARK_DRAIN (1.0f / 30.0f) // per second, unclaimed with no fuel
#define DARK_REFILL 0.25f // per second, claimed
#define MAX_STEP 0.1f // longest dt survival_step believes
#define MAX_GAME_TIME 1e9f // far beyond any play time, and still safe for the flicker's sines

game_state game;

void game_new(game_state *g) {
    *g = (game_state){ 0 };
    g->fuel = game_fuel_max(g);
    g->dark = 1.0f;
}

static bool in_table(int tier, int tiers) { return tier >= 0 && tier < tiers; }

// The comparisons are written so that NaN fails them.
bool game_valid(const game_state *g) {
    return in_table(g->tool_tier, TOOL_TIERS) && in_table(g->lamp_tier, LAMP_TIERS) && in_table(g->pack_tier, PACK_TIERS)
        && g->credits >= 0 && g->lamps >= 0
        && g->stake >= 0 && g->stake <= 100 && g->machine_owned == (g->stake == 100)
        && g->carried >= 0 && g->carried <= game_capacity(g)
        && g->fuel >= 0 && g->fuel <= game_fuel_max(g)
        && g->dark >= 0 && g->dark <= 1
        && g->game_time >= 0 && g->game_time <= MAX_GAME_TIME;
}

int econ_rate_hundredths(int stake) { return RATE_BASE + RATE_PER_STAKE * stake; }

int econ_sale_total(const game_state *g) { return g->carried * econ_rate_hundredths(g->stake) / 100; }

int econ_stake_cost(int stake) { return STAKE_COST_BASE + STAKE_COST_STEP * stake; }

int econ_next_cost(int kind, const game_state *g) {
    switch (kind) {
    case ECON_TOOL: return g->tool_tier < TOOL_TIERS - 1 ? TOOL_COST[g->tool_tier] : -1;
    case ECON_LAMP_TIER: return g->lamp_tier < LAMP_TIERS - 1 ? LAMP_COST[g->lamp_tier] : -1;
    case ECON_PACK: return g->pack_tier < PACK_TIERS - 1 ? PACK_COST[g->pack_tier] : -1;
    case ECON_LAMP: return PLACEABLE_LAMP_COST;
    case ECON_STAKE: return g->stake < 100 ? econ_stake_cost(g->stake) : -1;
    }
    return -1;
}

// Takes the price of `kind` if it is available and affordable.
static bool pay(game_state *g, int kind) {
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

bool econ_buy_lamp_tier(game_state *g) {
    if (!pay(g, ECON_LAMP_TIER)) return false;
    ++g->lamp_tier;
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

int game_capacity(const game_state *g) { return CAPACITY[g->pack_tier]; }
float game_fuel_max(const game_state *g) { return FUEL_MAX[g->lamp_tier]; }
int game_lamp_level(const game_state *g) { return LAMP_LEVEL_BY_TIER[g->lamp_tier]; }
float game_tool_speed(const game_state *g) { return TOOL_SPEED[g->tool_tier]; }

void survival_step(game_state *g, bool claimed, float dt) {
    if (!(dt > 0)) return;
    if (dt > MAX_STEP) dt = MAX_STEP;
    if (claimed) {
        g->dark += DARK_REFILL * dt;
        if (g->dark > 1.0f) g->dark = 1.0f;
    } else if (g->fuel > 0) {
        g->fuel -= FUEL_DRAIN * dt;
        if (g->fuel < 0) g->fuel = 0; // the rest of this step, at most 0.1 s, is ignored
    } else {
        g->dark -= DARK_DRAIN * dt;
        if (g->dark < 0) g->dark = 0;
    }
}

bool survival_lost(const game_state *g) { return g->dark <= 0; }

int game_apply_loss(game_state *g) {
    int dropped = g->carried;
    g->credits -= g->credits / LOSS_FEE_DIVISOR;
    g->carried = 0;
    g->fuel = game_fuel_max(g);
    g->dark = 1.0f;
    return dropped;
}
