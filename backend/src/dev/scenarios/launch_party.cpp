#include "scenarios.h"

namespace launch_party {

// The launch button (pressed = false is the lag measurement, which these bots never send)
BuildPayload press() {
    return build_payload<LaunchPartyPlayerInputPayload>([](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateLaunchPartyPlayerInputPayload(b, true);
    });
}

}  // namespace launch_party

// 2 scored rounds, summed. Lights take 4 s and the hidden wait for green 1.5–4 s, so green comes
// 5.5–8 s into a round and lasts 5 s: a press at +8200 or +8600 hits green for every seed (a
// reaction of 200–3100 ms), and a press at +2000 is a false start (5 s + the 1.5–4 s wait).
//   Ann  green +8600, then green +8200
//   Bob  green +8200 (beats Ann in round 1), then a false start
//   Cat  a false start in both rounds
//   Dan  never presses (10 s a round)
// Summed, the order is Ann, Bob, Cat, Dan for every seed. Either round alone would give another
// order (round 1: Bob first; round 2: Bob and Cat tie), so this checks the sum. No round ends
// early: Dan never presses.
Scenario launch_party_basic() {
    Scenario s;
    s.name = "launch_party_basic";
    s.game = "launch_party";
    s.seed = 2026;
    s.any_seed = true;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.inputs = {
        {.player = 0, .round = 1, .at = 8600, .build = launch_party::press()},
        {.player = 1, .round = 1, .at = 8200, .build = launch_party::press()},
        {.player = 2, .round = 1, .at = 2000, .build = launch_party::press()},
        {.player = 0, .round = 2, .at = 8200, .build = launch_party::press()},
        {.player = 1, .round = 2, .at = 2000, .build = launch_party::press()},
        {.player = 2, .round = 2, .at = 2000, .build = launch_party::press()},
    };
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}
