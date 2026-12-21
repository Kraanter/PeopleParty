#include "scenarios.h"

// Box2D: exact placements only on the recording platform. Teams are shuffled by the seed. Paddle
// input only counts in a round's play phase, which starts after the 5 s team prep, so the moves go
// from +5100 into round 1. The joystick value is held until the next one (also across rounds).
Scenario teambased_pong_basic() {
    Scenario s;
    s.name = "teambased_pong_basic";
    s.game = "teambased_pong";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.physics = true;
    s.inputs = {
        {.player = 0, .round = 1, .at = 5100, .build = joystick(0.0f, 1.0f)},
        {.player = 1, .round = 1, .at = 5100, .build = joystick(0.0f, -0.5f)},
        {.player = 2, .round = 1, .at = 5600, .build = joystick(0.0f, -1.0f)},
        {.player = 0, .round = 1, .at = 6500, .build = joystick(0.0f, -1.0f)},
        {.player = 1, .round = 1, .at = 7000, .build = joystick(0.0f, 1.0f)},
        {.player = 2, .round = 1, .at = 7500, .build = joystick(0.0f, 0.0f)},
    };
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {{"Dan", 1}, {"Cat", 2}, {"Ann", 3}, {"Bob", 3}};
    return s;
}

// 16 bots, elimination by team (8 v 8, then halves). In each round's play phase (after the 5 s team
// prep) every bot but #15–16 flips its paddle input every 700 ms, its phase set by its index, so
// a team's paddle wanders with the mix of its players.
Scenario teambased_pong_crowd() {
    Scenario s;
    s.name = "teambased_pong_crowd";
    s.game = "teambased_pong";
    s.seed = 2026;
    s.players = crowd_players(16);
    s.physics = true;
    for (int round = 1; round <= 4; round++) {
        for (int player = 0; player < 14; player++) {
            for (int k = 0; k < 6; k++) {
                float y = (player + k) % 2 == 0 ? 1.0f : -1.0f;
                s.inputs.push_back({.player = player, .round = round, .at = 5100 + 700 * k + 50 * player, .build = joystick(0.0f, y)});
            }
        }
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {
        {"Zoë 🎉", 1}, {"O'Brien", 2}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 3}, {"Sam", 3},
        {"محمد", 5}, {"Ål", 5}, {"Bo", 5}, {"Lotte", 5},
        {"WWWWWWWWWWWWWWWW", 9}, {"Maximilian Jr. 3", 9}, {"Anne-Sophie vd B", 9}, {"Jérôme Lefèvre", 9},
        {"李小龍", 9}, {"Noor", 9}, {"Daan", 9}, {"Tim", 9},
    };
    return s;
}
