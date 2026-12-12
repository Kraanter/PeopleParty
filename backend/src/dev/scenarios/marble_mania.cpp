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
    s.expected_placements = {{"Bob", 1}, {"Cat", 2}, {"Ann", 3}, {"Dan", 4}};
    return s;
}
