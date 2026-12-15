#include "probe.h"

int main(void) {
    game_state g;
    game_new(&g);
    CHECK_INT(g.credits, 0); CHECK_NEAR(g.fuel, 120, 1e-4); CHECK_NEAR(g.dark, 1, 1e-6); CHECK_INT(game_capacity(&g), 10);
    CHECK_INT(econ_rate_hundredths(0), 500); CHECK_INT(econ_rate_hundredths(1), 520);
    CHECK_INT(econ_rate_hundredths(50), 1500); CHECK_INT(econ_rate_hundredths(100), 2500);
    for (int s = 1; s <= 100; ++s) CHECK(econ_rate_hundredths(s) > econ_rate_hundredths(s - 1));
    CHECK_INT(econ_stake_cost(0), 50); CHECK_INT(econ_stake_cost(99), 1040);
    g.carried = 4; CHECK(econ_sell(&g)); CHECK_INT(g.credits, 20); CHECK_INT(g.carried, 0); CHECK(!econ_sell(&g));
    // Fractions add up over the units, and only the total is rounded down: 5.2 each.
    static const int sold[] = { 1, 4, 5, 9, 10, 60 }, paid[] = { 5, 20, 26, 46, 52, 312 };
    for (int i = 0; i < 6; ++i) {
        game_state s = { .stake = 1, .carried = sold[i], .credits = 7 };
        CHECK_INT(econ_sale_total(&s), paid[i]);
        CHECK(econ_sell(&s)); CHECK_INT(s.credits, 7 + paid[i]); CHECK_INT(s.carried, 0);
    }
    g.credits = 399; CHECK(!econ_buy_tool(&g)); CHECK_INT(g.credits, 399); CHECK_INT(g.tool_tier, 0);
    g.credits = 1900; CHECK(econ_buy_tool(&g)); CHECK(econ_buy_tool(&g)); CHECK_INT(g.credits, 0);
    CHECK(!econ_buy_tool(&g)); CHECK_INT(econ_next_cost(ECON_TOOL, &g), -1);
    g.credits = 40; CHECK(econ_buy_lamp(&g)); CHECK_INT(g.lamps, 1);
    g.stake = 99; g.credits = 1040; CHECK(econ_buy_stake(&g)); CHECK_INT(g.stake, 100); CHECK(g.machine_owned);
    CHECK(!econ_buy_stake(&g));

    // Tiers: cost, effect, refusal when poor, then maxed.
    static const int lamp_cost[] = { 250, 800, 2000 }, pack_cost[] = { 200, 700, 1800 }, tool_cost[] = { 400, 1500 };
    static const int cap[] = { 10, 20, 35, 60 }, level[] = { 7, 9, 11, 13 };
    static const float fuel[] = { 120, 180, 270, 400 }, speed[] = { 1.0f, 1.6f, 2.4f };
    game_new(&g);
    for (int t = 0; t < 3; ++t) {
        CHECK_INT(g.lamp_tier, t); CHECK_INT(econ_next_cost(ECON_LAMP_TIER, &g), lamp_cost[t]);
        CHECK_INT(econ_next_cost(ECON_PACK, &g), pack_cost[t]);
        g.credits = lamp_cost[t] - 1; CHECK(!econ_buy_lamp_tier(&g)); CHECK_INT(g.credits, lamp_cost[t] - 1);
        g.credits = pack_cost[t] - 1; CHECK(!econ_buy_pack(&g)); CHECK_INT(g.credits, pack_cost[t] - 1);
        float before = game_fuel_max(&g);
        g.credits = lamp_cost[t]; CHECK(econ_buy_lamp_tier(&g)); CHECK_INT(g.credits, 0);
        CHECK(game_fuel_max(&g) > before);
        g.credits = pack_cost[t]; CHECK(econ_buy_pack(&g)); CHECK_INT(g.credits, 0);
    }
    for (int t = 0; t < 2; ++t) {
        CHECK_INT(econ_next_cost(ECON_TOOL, &g), tool_cost[t]);
        g.credits = tool_cost[t] - 1; CHECK(!econ_buy_tool(&g)); CHECK_INT(g.credits, tool_cost[t] - 1);
        g.credits = tool_cost[t]; CHECK(econ_buy_tool(&g)); CHECK_INT(g.credits, 0);
    }
    CHECK_INT(g.lamp_tier, 3); CHECK_INT(g.pack_tier, 3); CHECK_INT(g.tool_tier, 2);
    g.credits = 100000;
    CHECK_INT(econ_next_cost(ECON_LAMP_TIER, &g), -1); CHECK(!econ_buy_lamp_tier(&g));
    CHECK_INT(econ_next_cost(ECON_PACK, &g), -1); CHECK(!econ_buy_pack(&g));
    CHECK_INT(econ_next_cost(ECON_TOOL, &g), -1); CHECK(!econ_buy_tool(&g));
    CHECK_INT(g.credits, 100000);
    CHECK_INT(econ_next_cost(ECON_LAMP, &g), 40); CHECK_INT(econ_next_cost(ECON_STAKE, &g), 50);
    g.stake = 100; CHECK_INT(econ_next_cost(ECON_STAKE, &g), -1);
    for (int t = 0; t < 4; ++t) {
        game_new(&g); g.lamp_tier = g.pack_tier = t; g.tool_tier = t < 3 ? t : 2;
        CHECK_INT(game_capacity(&g), cap[t]); CHECK_INT(game_lamp_level(&g), level[t]);
        CHECK_NEAR(game_fuel_max(&g), fuel[t], 1e-4); CHECK_NEAR(game_tool_speed(&g), speed[g.tool_tier], 1e-6);
    }
    game_new(&g); g.credits = 39; CHECK(!econ_buy_lamp(&g)); CHECK_INT(g.lamps, 0); CHECK_INT(g.credits, 39);
    g.credits = 49; CHECK(!econ_buy_stake(&g)); CHECK_INT(g.stake, 0); CHECK_INT(g.credits, 49);

    // Survival.
    game_new(&g); survival_step(&g, false, 0.1f); CHECK_NEAR(g.fuel, 119.9f, 1e-3);
    survival_step(&g, true, 0.1f); CHECK_NEAR(g.fuel, 119.9f, 1e-3);
    g.fuel = 0; for (int i = 0; i < 150; ++i) survival_step(&g, false, 0.1f);
    CHECK_NEAR(g.dark, 0.5f, 1e-3); CHECK(!survival_lost(&g));
    for (int i = 0; i < 20; ++i) survival_step(&g, true, 0.1f); CHECK_NEAR(g.dark, 1.0f, 1e-6);
    for (int i = 0; i < 301; ++i) survival_step(&g, false, 0.1f); CHECK(survival_lost(&g));
    CHECK(g.dark >= 0 && g.fuel >= 0);

    // Dark drains only without fuel; fuel stops at 0 and dark stays in range.
    game_new(&g); g.fuel = 0.05f; survival_step(&g, false, 0.1f);
    CHECK(g.fuel == 0); CHECK_NEAR(g.dark, 1, 1e-6);
    g.dark = 0.2f; survival_step(&g, true, 0.1f); CHECK_NEAR(g.dark, 0.225f, 1e-5);
    for (int i = 0; i < 100; ++i) survival_step(&g, true, 0.1f);
    CHECK(g.dark <= 1);

    // Loss.
    game_new(&g); g.credits = 1000; g.carried = 7; g.stake = 12; g.lamps = 3; g.fuel = 0; g.dark = 0;
    CHECK_INT(game_apply_loss(&g), 7); CHECK_INT(g.credits, 750); CHECK_INT(g.carried, 0);
    CHECK_INT(g.stake, 12); CHECK_INT(g.lamps, 3); CHECK_NEAR(g.fuel, 120, 1e-4); CHECK_NEAR(g.dark, 1, 1e-6);

    // A long hitch counts as 0.1 s; zero and negative dt change nothing.
    game_new(&g); survival_step(&g, false, 5.0f); CHECK_NEAR(g.fuel, 119.9f, 1e-3);
    g.fuel = 0; g.dark = 0.01f; survival_step(&g, false, 2.0f); CHECK(!survival_lost(&g));
    game_new(&g); g.fuel = 50; g.dark = 0.5f;
    survival_step(&g, false, 0); survival_step(&g, false, -1); survival_step(&g, true, -1);
    CHECK_NEAR(g.fuel, 50, 1e-6); CHECK_NEAR(g.dark, 0.5f, 1e-6);
    g.fuel = 0; survival_step(&g, false, -1); survival_step(&g, true, 0); CHECK_NEAR(g.dark, 0.5f, 1e-6);
    PROBE_END();
}
