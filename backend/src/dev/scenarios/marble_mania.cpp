#include "scenarios.h"

namespace marble_mania {

BuildPayload lock() {
    return build_payload<MarbleManiaPlayerInputPayload>([](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateMarbleManiaPlayerInputPayload(b, true);
    });
}

// Moves the marble sideways in the drop zone from `at` for `hold` ms (JoystickData is held until
// the next one; this game ignores JoystickEvent)
void slide(Scenario& s, int player, int at, int hold, float x) {
    s.inputs.push_back({.player = player, .at = at, .build = joystick(x, 0.0f)});
    s.inputs.push_back({.player = player, .at = at + hold, .build = joystick(0.0f, 0.0f)});
}

}  // namespace marble_mania

// Box2D: exact placements only on the recording platform. Each bot slides its marble during the
// 15 s placement and locks in; Dan never locks, so the countdown starts the drop at 15 s.
Scenario marble_mania_basic() {
    Scenario s;
    s.name = "marble_mania_basic";
    s.game = "marble_mania";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.physics = true;
    marble_mania::slide(s, 0, 500, 1000, 1.0f);
    marble_mania::slide(s, 1, 500, 2000, -1.0f);
    marble_mania::slide(s, 2, 1000, 1000, 0.5f);
    marble_mania::slide(s, 3, 1000, 2000, -0.5f);
    s.inputs.push_back({.player = 0, .at = 2000, .build = marble_mania::lock()});
    s.inputs.push_back({.player = 1, .at = 3000, .build = marble_mania::lock()});
    s.inputs.push_back({.player = 2, .at = 4000, .build = marble_mania::lock()});
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {{"Bob", 1}, {"Ann", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}

// 16 bots. Each slides its marble a different way during the 15 s placement (alternating sides,
// two speeds, 0.4–1 s) and locks in, staggered from 2 s; #14 slides but never locks, and #15–16 do
// nothing, so the placement runs its full 15 s.
Scenario marble_mania_crowd() {
    Scenario s;
    s.name = "marble_mania_crowd";
    s.game = "marble_mania";
    s.seed = 2026;
    s.players = crowd_players(16);
    s.physics = true;
    for (int player = 0; player < 14; player++) {
        float speed = (player % 3 == 0 ? 1.0f : 0.5f) * (player % 2 == 0 ? 1.0f : -1.0f);
        marble_mania::slide(s, player, 300 + 100 * player, 400 + 200 * (player % 4), speed);
        if (player < 13) s.inputs.push_back({.player = player, .at = 2000 + 400 * player, .build = marble_mania::lock()});
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {
        {"李小龍", 1}, {"Ål", 2}, {"Noor", 3}, {"WWWWWWWWWWWWWWWW", 4},
        {"Zoë 🎉", 5}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 6}, {"Maximilian Jr. 3", 7}, {"Lotte", 8},
        {"Anne-Sophie vd B", 9}, {"Jérôme Lefèvre", 10}, {"Tim", 11}, {"O'Brien", 12},
        {"Daan", 13}, {"Bo", 14}, {"محمد", 15}, {"Sam", 16},
    };
    return s;
}
