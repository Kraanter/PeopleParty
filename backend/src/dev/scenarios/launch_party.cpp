#include "scenarios.h"

namespace launch_party {

// The launch button (pressed = false is the lag measurement, which these bots never send)
BuildPayload press() {
    return build_payload<LaunchPartyPlayerInputPayload>([](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateLaunchPartyPlayerInputPayload(b, true);
    });
}

}  // namespace launch_party

// Round 1 is the practice round, round 2 the scored one. Lights take 4 s and the hidden wait for
// green 1.5–4 s, so green comes 5.5–8 s into a round and lasts 5 s: a press at +8200 or +8600 hits
// green for every seed. Cat false-starts during the lights (5 s + the wait), Dan never presses
// (10 s). Phase 3c turns LaunchParty into 2 scored rounds and rewrites this scenario.
Scenario launch_party_basic() {
    Scenario s;
    s.name = "launch_party_basic";
    s.game = "launch_party";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    for (int round : {1, 2}) {
        s.inputs.push_back({.player = 0, .round = round, .at = 8200, .build = launch_party::press()});
        s.inputs.push_back({.player = 1, .round = round, .at = 8600, .build = launch_party::press()});
        s.inputs.push_back({.player = 2, .round = round, .at = 2000, .build = launch_party::press()});
    }
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}
