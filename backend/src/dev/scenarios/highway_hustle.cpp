#include "scenarios.h"

namespace highway_hustle {

// Holds the joystick at (x, y) from `at` for `hold` ms: Start + Data, then Stop
void steer(Scenario& s, int player, int at, int hold, float x, float y) {
    s.inputs.push_back({.player = player, .at = at, .build = joystick_start()});
    s.inputs.push_back({.player = player, .at = at, .build = joystick(x, y)});
    s.inputs.push_back({.player = player, .at = at + hold, .build = joystick_stop()});
}

}  // namespace highway_hustle

// Physics-like (float car movement, seeded traffic): exact placements only on the recording
// platform. Each bot changes lane once at its own time (blind: it can't see the traffic); Dan stays
// put. All moves happen in the first 12 s, before the first cars arrive (about 22 s in).
Scenario highway_hustle_basic() {
    Scenario s;
    s.name = "highway_hustle_basic";
    s.game = "highway_hustle";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.physics = true;
    highway_hustle::steer(s, 0, 6000, 400, 0.0f, 1.0f);
    highway_hustle::steer(s, 1, 9000, 400, 0.0f, -1.0f);
    highway_hustle::steer(s, 2, 12000, 1000, 1.0f, 0.0f);
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {{"Bob", 1}, {"Dan", 2}, {"Ann", 3}, {"Cat", 4}};
    return s;
}

// The 12 bots the game allows: the first 12 of the crowd roster. After the 5 s setup, bots 1–9
// change lane once each, 1.5 s apart and alternating up and down, before the traffic arrives;
// bots 10–12 never move.
Scenario highway_hustle_crowd() {
    Scenario s;
    s.name = "highway_hustle_crowd";
    s.game = "highway_hustle";
    s.seed = 2026;
    s.players = crowd_players(12);
    s.physics = true;
    for (int player = 0; player < 9; player++) {
        highway_hustle::steer(s, player, 6000 + 1500 * player, 400, 0.0f, player % 2 == 0 ? 1.0f : -1.0f);
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {
        {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 1}, {"Anne-Sophie vd B", 2}, {"Bo", 3}, {"Maximilian Jr. 3", 4},
        {"O'Brien", 5}, {"Jérôme Lefèvre", 6}, {"WWWWWWWWWWWWWWWW", 7}, {"Ål", 8},
        {"Zoë 🎉", 9}, {"李小龍", 10}, {"Sam", 11}, {"محمد", 12},
    };
    return s;
}
