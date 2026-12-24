#include "probe.h"

static void survive(game_state *g, bool claimed, int steps) {
    for (int i = 0; i < steps; ++i) survival_step(g, claimed, false, 0.1f);
}

static void test_start_and_holding(void) {
    game_state g; game_new(&g);
    CHECK_INT(g.lamps, 1); CHECK(g.held == HELD_LAMP); CHECK(!g.has_lantern); CHECK_NEAR(g.fuel, 0, 1e-6);
    CHECK_INT(game_light_level(&g), 10); CHECK(game_valid(&g));
    CHECK(game_select(&g, HELD_TOOL)); CHECK_INT(game_light_level(&g), 0);
    game_toggle_held(&g); CHECK(g.held == HELD_LAMP);
    game_toggle_held(&g); CHECK(g.held == HELD_TOOL);

    // No lamp in stock, none in hand.
    game_new(&g); g.lamps = 0; g.held = HELD_TOOL;
    CHECK(!game_select(&g, HELD_LAMP)); CHECK(g.held == HELD_TOOL);
    game_toggle_held(&g); CHECK(g.held == HELD_TOOL);
    CHECK(game_select(&g, HELD_TOOL));

    // A bought lamp goes into stock, not into the hand.
    g.credits = 40; CHECK(econ_buy_lamp(&g)); CHECK_INT(g.lamps, 1); CHECK(g.held == HELD_TOOL);
    CHECK_INT(game_light_level(&g), 0); CHECK(game_valid(&g));
    CHECK(game_select(&g, HELD_LAMP)); CHECK_INT(game_light_level(&g), 10);
}

static void test_ladders(void) {
    game_state g; game_new(&g);
    CHECK_INT(g.ladders, 0); CHECK(!game_select(&g, HELD_LADDER)); CHECK(g.held == HELD_LAMP);
    g.credits = 59; CHECK(!econ_buy_ladder(&g)); CHECK_INT(g.ladders, 0);
    g.credits = 120; CHECK(econ_buy_ladder(&g)); CHECK(econ_buy_ladder(&g)); CHECK_INT(g.ladders, 2); CHECK_INT(g.credits, 0);
    CHECK_INT(econ_next_cost(ECON_LADDER, &g), 60);
    CHECK(game_select(&g, HELD_LADDER)); CHECK(g.held == HELD_LADDER); CHECK(game_valid(&g));
    // cycling: tool -> lamp -> ladder -> tool
    game_select(&g, HELD_TOOL); game_toggle_held(&g); CHECK(g.held == HELD_LAMP);
    game_toggle_held(&g); CHECK(g.held == HELD_LADDER); game_toggle_held(&g); CHECK(g.held == HELD_TOOL);
    // skipping: no lamps, tool goes straight to ladder
    g.lamps = 0; game_toggle_held(&g); CHECK(g.held == HELD_LADDER); game_toggle_held(&g); CHECK(g.held == HELD_TOOL);
    // no ladders: lamp goes back to the tool
    game_new(&g); game_toggle_held(&g); CHECK(g.held == HELD_TOOL);
    game_toggle_held(&g); CHECK(g.held == HELD_LAMP); game_toggle_held(&g); CHECK(g.held == HELD_TOOL);
    // invalid: ladder in hand with none, or a negative stock
    game_state bad = g; bad.held = HELD_LADDER; bad.ladders = 0; CHECK(!game_valid(&bad));
    bad = g; bad.ladders = -1; CHECK(!game_valid(&bad));
    // a loss keeps ladders, and a ladder in hand
    g.ladders = 3; g.lamps = 0; g.credits = 100; game_select(&g, HELD_LADDER); g.dark = 0;
    game_apply_loss(&g); CHECK_INT(g.ladders, 3); CHECK(g.held == HELD_LADDER); CHECK(game_valid(&g));
    // with a ladder in stock, a lamp in hand and none left still falls back to the tool
    g.held = HELD_LAMP; g.lamps = 0; game_apply_loss(&g); CHECK(g.held == HELD_TOOL); CHECK(game_valid(&g));
    // Holding a ladder gives no light: the dark drains as with the tool.
    game_new(&g); g.ladders = 1; game_select(&g, HELD_LADDER);
    CHECK_INT(game_light_level(&g), 0);
    survive(&g, false, 150); CHECK_NEAR(g.dark, 0.5f, 1e-3);
}

static void test_lantern(void) {
    game_state g; game_new(&g);
    CHECK_NEAR(game_fuel_max(&g), 0, 0); CHECK_INT(econ_next_cost(ECON_LANTERN, &g), 1000);
    g.credits = 999; CHECK(!econ_buy_lantern(&g)); CHECK(!g.has_lantern);
    CHECK_INT(g.credits, 999); CHECK_NEAR(g.fuel, 0, 0);
    g.credits = 1000; CHECK(econ_buy_lantern(&g)); CHECK(g.has_lantern); CHECK_INT(g.credits, 0);
    CHECK_NEAR(g.fuel, 300, 1e-4); CHECK_NEAR(game_fuel_max(&g), 300, 1e-4); CHECK_INT(game_light_level(&g), 15);
    CHECK(g.held == HELD_LAMP); CHECK(game_valid(&g));
    g.credits = 5000; g.fuel = 7;
    CHECK_INT(econ_next_cost(ECON_LANTERN, &g), -1); CHECK(!econ_buy_lantern(&g));
    CHECK_INT(g.credits, 5000); CHECK_NEAR(g.fuel, 7, 0);

    // Worn, so it shines whatever is in hand; without fuel, the hand decides.
    CHECK(game_select(&g, HELD_TOOL)); CHECK_INT(game_light_level(&g), 15);
    g.fuel = 0; CHECK_INT(game_light_level(&g), 0);
    CHECK(game_select(&g, HELD_LAMP)); CHECK_INT(game_light_level(&g), 10);
}

static void test_survival(void) {
    // A lamp in hand keeps the dark off for free, and doesn't refill the meter.
    game_state g; game_new(&g);
    survive(&g, false, 100); CHECK_NEAR(g.dark, 1, 1e-6); CHECK_NEAR(g.fuel, 0, 0);
    g.dark = 0.4f; survive(&g, false, 100); CHECK_NEAR(g.dark, 0.4f, 0); CHECK_INT(g.lamps, 1);
    g.dark = 1;
    // The tool alone doesn't.
    game_select(&g, HELD_TOOL);
    survive(&g, false, 150); CHECK_NEAR(g.dark, 0.5f, 1e-3); CHECK(!survival_lost(&g));
    survive(&g, true, 20); CHECK_NEAR(g.dark, 1, 1e-6);
    g.dark = 0.2f; survive(&g, true, 1); CHECK_NEAR(g.dark, 0.225f, 1e-5);
    survive(&g, true, 100); CHECK(g.dark <= 1);
    survive(&g, false, 301); CHECK(survival_lost(&g)); CHECK(g.dark >= 0 && g.fuel >= 0);

    // The lantern burns outside claimed light only, whatever is in hand.
    for (held_item h = HELD_TOOL; h <= HELD_LAMP; ++h) {
        game_new(&g); g.has_lantern = true; g.fuel = 300; game_select(&g, h);
        survive(&g, false, 1); CHECK_NEAR(g.fuel, 299.9f, 1e-3); CHECK_NEAR(g.dark, 1, 0);
        survive(&g, true, 1); CHECK_NEAR(g.fuel, 299.9f, 1e-3);
    }

    // It goes out with a lamp in hand: that lamp still shines, and still keeps the dark off.
    game_new(&g); g.has_lantern = true; g.fuel = 0.05f;
    CHECK_INT(game_light_level(&g), 15);
    survive(&g, false, 1); CHECK(g.fuel == 0); CHECK_INT(game_light_level(&g), 10);
    survive(&g, false, 50); CHECK_NEAR(g.dark, 1, 1e-6);
    // With the tool in hand the dark comes, from the next step on.
    game_select(&g, HELD_TOOL); g.fuel = 0.05f;
    survive(&g, false, 1); CHECK(g.fuel == 0); CHECK_NEAR(g.dark, 1, 1e-6);
    survive(&g, false, 150); CHECK_NEAR(g.dark, 0.5f, 1e-3);

    // A long hitch counts as 0.1 s; zero and negative dt change nothing.
    game_new(&g); g.has_lantern = true; g.fuel = 300; game_select(&g, HELD_TOOL);
    survival_step(&g, false, false, 5.0f); CHECK_NEAR(g.fuel, 299.9f, 1e-3);
    g.fuel = 0; g.dark = 0.01f; survival_step(&g, false, false, 2.0f); CHECK(!survival_lost(&g));
    g.fuel = 50; g.dark = 0.5f;
    survival_step(&g, false, false, 0); survival_step(&g, false, false, -1); survival_step(&g, true, false, -1);
    CHECK_NEAR(g.fuel, 50, 1e-6); CHECK_NEAR(g.dark, 0.5f, 1e-6);
    g.fuel = 0; survival_step(&g, false, false, -1); survival_step(&g, true, false, 0); CHECK_NEAR(g.dark, 0.5f, 1e-6);
}

static void test_lifeline(void) {
    game_state g;
    game_new(&g); g.lamps = 0; g.held = HELD_TOOL; g.credits = 39;
    CHECK(game_lifeline(&g)); CHECK_INT(g.lamps, 1); CHECK_INT(g.credits, 39);
    CHECK(g.held == HELD_TOOL); CHECK(game_valid(&g)); // into stock, like a bought one
    CHECK(!game_lifeline(&g)); CHECK_INT(g.lamps, 1);
    g.lamps = 0; g.credits = 40; CHECK(!game_lifeline(&g)); CHECK_INT(g.lamps, 0);
}

static void test_loss(void) {
    // The lantern comes back full, and the lamps and the hand stay as they were.
    game_state g; game_new(&g); g.has_lantern = true; g.fuel = 3; g.credits = 1000; g.carried = 2; g.stake = 12; g.dark = 0;
    CHECK_INT(game_apply_loss(&g), 2); CHECK(g.has_lantern); CHECK_INT(g.lamps, 1); CHECK_NEAR(g.fuel, 300, 1e-4);
    CHECK_INT(g.credits, 750); CHECK_INT(g.carried, 0); CHECK_INT(g.stake, 12); CHECK_NEAR(g.dark, 1, 0);
    CHECK(g.held == HELD_LAMP); CHECK(game_valid(&g));
    // With lamps in stock and the tool in hand, which is how the dark usually wins.
    game_new(&g); g.lamps = 3; game_select(&g, HELD_TOOL); g.dark = 0;
    CHECK_INT(game_apply_loss(&g), 0); CHECK_INT(g.lamps, 3); CHECK(g.held == HELD_TOOL);
    CHECK_NEAR(g.fuel, 0, 0); CHECK(!g.has_lantern); CHECK(game_valid(&g));
    // Without any, the hand can only hold the tool.
    g.lamps = 0; g.held = HELD_LAMP; game_apply_loss(&g); CHECK(g.held == HELD_TOOL); CHECK(game_valid(&g));
}

static void test_valid(void) {
    game_state new_game; game_new(&new_game);
    game_state g = new_game; g.held = HELD_TOOL; CHECK(game_valid(&g));
    g.lamps = 0; CHECK(game_valid(&g));
    g.held = HELD_LAMP; CHECK(!game_valid(&g));
    g = new_game; g.held = (held_item)3; CHECK(!game_valid(&g));
    g.held = (held_item)-1; CHECK(!game_valid(&g));
    g = new_game; g.fuel = 0.1f; CHECK(!game_valid(&g)); // no lantern to hold it
    g.has_lantern = true; CHECK(game_valid(&g));
    g.fuel = 0; CHECK(game_valid(&g));
    g.fuel = 300; CHECK(game_valid(&g));
    g.fuel = 300.5f; CHECK(!game_valid(&g));
    g.fuel = -1; CHECK(!game_valid(&g));
    g.fuel = NAN; CHECK(!game_valid(&g));
}

static void test_beacons(void) {
    game_state g; game_new(&g);
    CHECK_INT(g.beacons, 0); CHECK(!game_select(&g, HELD_BEACON));
    g.credits = 49; CHECK(!econ_buy_beacon(&g)); g.credits = 100; CHECK(econ_buy_beacon(&g)); CHECK(econ_buy_beacon(&g));
    CHECK_INT(g.beacons, 2); CHECK_INT(g.credits, 0); CHECK_INT(econ_next_cost(ECON_BEACON, &g), 50);
    g.ladders = 1; game_select(&g, HELD_TOOL);
    game_toggle_held(&g); CHECK(g.held == HELD_LAMP); game_toggle_held(&g); CHECK(g.held == HELD_LADDER);
    game_toggle_held(&g); CHECK(g.held == HELD_BEACON); game_toggle_held(&g); CHECK(g.held == HELD_TOOL);
    g.lamps = 0; g.ladders = 0; game_toggle_held(&g); CHECK(g.held == HELD_BEACON);
    CHECK_INT(game_light_level(&g), 0);
    game_state bad = g; bad.beacons = 0; CHECK(!game_valid(&bad));
    g.credits = 100; game_apply_loss(&g); CHECK_INT(g.beacons, 2);
}

// The blade is bought once, and the count of wild specters is bounded.
static void test_blade(void) {
    CHECK_INT(stake_bonus(0), 1); CHECK_INT(stake_bonus(24), 1); CHECK_INT(stake_bonus(25), 2); CHECK_INT(stake_bonus(100), 5);
    CHECK_INT(stake_bonus(100), SPECTERS_PER_CACHE_MAX);
    game_state g; game_new(&g);
    CHECK_INT(g.specters_left, 60); CHECK(!g.has_blade); CHECK_INT(econ_next_cost(ECON_BLADE, &g), 3000);
    g.credits = 2999; CHECK(!econ_buy_blade(&g)); CHECK(!g.has_blade); CHECK_INT(g.credits, 2999);
    g.credits = 3000; CHECK(econ_buy_blade(&g)); CHECK(g.has_blade); CHECK_INT(g.credits, 0);
    g.credits = 9000; CHECK(!econ_buy_blade(&g)); CHECK_INT(econ_next_cost(ECON_BLADE, &g), -1); CHECK_INT(g.credits, 9000);
    g.specters_left = 0; CHECK(game_valid(&g));
    g.specters_left = 61; CHECK(!game_valid(&g));
    g.specters_left = -1; CHECK(!game_valid(&g));
}

int main(void) {
    game_state g;
    game_new(&g);
    CHECK_INT(g.credits, 0); CHECK_NEAR(g.dark, 1, 1e-6); CHECK_INT(game_capacity(&g), 10);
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
    g.credits = 40; CHECK(econ_buy_lamp(&g)); CHECK_INT(g.lamps, 2);
    g.stake = 99; g.credits = 1040; CHECK(econ_buy_stake(&g)); CHECK_INT(g.stake, 100); CHECK(g.machine_owned);
    CHECK(!econ_buy_stake(&g));

    // Tiers: cost, effect, refusal when poor, then maxed.
    static const int pack_cost[] = { 200, 700, 1800 }, tool_cost[] = { 400, 1500 };
    static const int cap[] = { 10, 20, 35, 60 };
    static const float speed[] = { 1.0f, 1.6f, 2.4f };
    game_new(&g);
    for (int t = 0; t < 3; ++t) {
        CHECK_INT(g.pack_tier, t); CHECK_INT(econ_next_cost(ECON_PACK, &g), pack_cost[t]);
        g.credits = pack_cost[t] - 1; CHECK(!econ_buy_pack(&g)); CHECK_INT(g.credits, pack_cost[t] - 1);
        g.credits = pack_cost[t]; CHECK(econ_buy_pack(&g)); CHECK_INT(g.credits, 0);
    }
    for (int t = 0; t < 2; ++t) {
        CHECK_INT(econ_next_cost(ECON_TOOL, &g), tool_cost[t]);
        g.credits = tool_cost[t] - 1; CHECK(!econ_buy_tool(&g)); CHECK_INT(g.credits, tool_cost[t] - 1);
        g.credits = tool_cost[t]; CHECK(econ_buy_tool(&g)); CHECK_INT(g.credits, 0);
    }
    CHECK_INT(g.pack_tier, 3); CHECK_INT(g.tool_tier, 2);
    g.credits = 100000;
    CHECK_INT(econ_next_cost(ECON_PACK, &g), -1); CHECK(!econ_buy_pack(&g));
    CHECK_INT(econ_next_cost(ECON_TOOL, &g), -1); CHECK(!econ_buy_tool(&g));
    CHECK_INT(g.credits, 100000);
    CHECK_INT(econ_next_cost(ECON_LAMP, &g), 40); CHECK_INT(econ_next_cost(ECON_STAKE, &g), 50);
    g.stake = 100; CHECK_INT(econ_next_cost(ECON_STAKE, &g), -1);
    for (int t = 0; t < 4; ++t) {
        game_new(&g); g.pack_tier = t; g.tool_tier = t < 3 ? t : 2;
        CHECK_INT(game_capacity(&g), cap[t]); CHECK_NEAR(game_tool_speed(&g), speed[g.tool_tier], 1e-6);
    }
    game_new(&g); g.credits = 39; CHECK(!econ_buy_lamp(&g)); CHECK_INT(g.lamps, 1); CHECK_INT(g.credits, 39);
    g.credits = 49; CHECK(!econ_buy_stake(&g)); CHECK_INT(g.stake, 0); CHECK_INT(g.credits, 49);

    // The word DARK: a hit takes one letter's worth, from the K on.
    game_new(&g); survival_hit(&g);
    for (int i = 0; i < 4; ++i) CHECK_NEAR(dark_letter_lit(g.dark, i), i < 3, 1e-5);
    g.dark = 0.625f; survival_hit(&g);
    CHECK_NEAR(dark_letter_lit(g.dark, 0), 1, 1e-5); CHECK_NEAR(dark_letter_lit(g.dark, 1), 0.5f, 1e-5);
    CHECK_NEAR(dark_letter_lit(g.dark, 2), 0, 1e-5); CHECK_NEAR(dark_letter_lit(0, 0), 0, 0); CHECK_NEAR(dark_letter_lit(1, 3), 1, 0);

    test_start_and_holding();
    test_ladders();
    test_beacons();
    test_blade();
    test_lantern();
    test_survival();
    test_lifeline();
    test_loss();
    test_valid();
    PROBE_END();
}
