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
