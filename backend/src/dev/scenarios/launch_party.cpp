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

// 16 bots over 2 rounds. A press at +8200..+9700 always hits green (5.5–8 s in, for 5 s), and a
// later press is a slower reaction whatever the seed; a false start (+2000) costs 5 s plus the wait
// still left, more than any green reaction; no press costs 10 s.
//   #1, #2   fast both rounds
//   #3–6     fast in round 1, slow in round 2
//   #7–10    slow in round 1, fast in round 2 (interleaved with #3–6 by 50 ms)
//   #11, #12 false start both rounds: they tie
//   #13      false start, then fast; #14 false start, then slow
//   #15, #16 never press: they tie last
Scenario launch_party_crowd() {
    Scenario s;
    s.name = "launch_party_crowd";
    s.game = "launch_party";
    s.seed = 2026;
    s.any_seed = true;
    s.players = crowd_players(16);
    auto press = [&s](int player, int round, int at) {
        s.inputs.push_back({.player = player, .round = round, .at = at, .build = launch_party::press()});
    };
    for (int player = 0; player < 2; player++) {
        press(player, 1, 8200 + 50 * player);
        press(player, 2, 8200 + 50 * player);
    }
    for (int k = 0; k < 4; k++) {
        press(2 + k, 1, 8300 + 50 * k);
        press(2 + k, 2, 9200 + 50 * k);
        press(6 + k, 1, 9250 + 50 * k);
        press(6 + k, 2, 8300 + 50 * k);
    }
    for (int player : {10, 11}) {
        press(player, 1, 2000);
        press(player, 2, 2000);
    }
    press(12, 1, 2000);
    press(12, 2, 8700);
    press(13, 1, 2000);
    press(13, 2, 9700);
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 2}, {"Maximilian Jr. 3", 3}, {"李小龍", 4},
        {"Anne-Sophie vd B", 5}, {"محمد", 6}, {"Jérôme Lefèvre", 7}, {"O'Brien", 8},
        {"Zoë 🎉", 9}, {"Ål", 10}, {"Noor", 11}, {"Daan", 12},
        {"Bo", 13}, {"Sam", 13}, {"Lotte", 15}, {"Tim", 15},
    };
    return s;
}
