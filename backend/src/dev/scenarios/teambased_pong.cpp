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
