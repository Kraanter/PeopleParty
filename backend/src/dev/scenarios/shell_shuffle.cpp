#include "scenarios.h"

#include "../../minigames/shell_shuffle/shell_shuffle_mini_game.h"

namespace shell_shuffle {

// Points at the cup that hides the ball (left-to-right position), or at its right-hand neighbour
BuildPayload guess(bool correct) {
    return build_payload<ShellShufflePlayerInputPayload>([correct](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
        auto& game = static_cast<ShellShuffle_MiniGame&>(ctx.minigame);
        int ball = game.get_ball_position_index();
        int cup = correct ? ball : (ball + 1) % game.cup_count();
        return CreateShellShufflePlayerInputPayload(b, (uint16_t)cup);
    });
}

}  // namespace shell_shuffle

// Elimination: reveal, shuffle, guess. In rounds 1–3 the guess phase runs from about +7 s to +14.4 s,
// so the guesses go 8 s into each round. Dan is wrong in round 1, Cat in round 2, Bob in round 3;
// Ann survives.
Scenario shell_shuffle_basic() {
    Scenario s;
    s.name = "shell_shuffle_basic";
    s.game = "shell_shuffle";
    s.seed = 2026;
    s.any_seed = true;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    for (int round : {1, 2, 3}) {
        s.inputs.push_back({.player = 0, .round = round, .at = 8000, .build = shell_shuffle::guess(true)});
        s.inputs.push_back({.player = 1, .round = round, .at = 8000, .build = shell_shuffle::guess(round < 3)});
        if (round <= 2) s.inputs.push_back({.player = 2, .round = round, .at = 8000, .build = shell_shuffle::guess(round < 2)});
        if (round <= 1) s.inputs.push_back({.player = 3, .round = round, .at = 8000, .build = shell_shuffle::guess(false)});
    }
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}

// 16 bots, elimination. Guesses go 10 s into each round: inside the guess window of rounds 1–6
// (reveal, then 4 + round swaps that get faster). The round each bot goes out in: #15–16 never
// guess (round 1), #12–14 wrong in round 1, #8–11 in round 2, #5–7 in round 3, #3–4 in round 4,
// #2 in round 5; #1 is always right and is left alone.
Scenario shell_shuffle_crowd() {
    Scenario s;
    s.name = "shell_shuffle_crowd";
    s.game = "shell_shuffle";
    s.seed = 2026;
    s.any_seed = true;
    s.players = crowd_players(16);
    const int out_in_round[] = {0, 5, 4, 4, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1};
    for (int round = 1; round <= 5; round++) {
        for (int player = 0; player < 14; player++) {
            int out = out_in_round[player];
            if (out != 0 && out < round) continue;
            s.inputs.push_back({.player = player, .round = round, .at = 10000, .build = shell_shuffle::guess(out != round)});
        }
    }
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 2}, {"Maximilian Jr. 3", 3}, {"Anne-Sophie vd B", 3},
        {"Jérôme Lefèvre", 5}, {"Zoë 🎉", 5}, {"李小龍", 5}, {"محمد", 8},
        {"O'Brien", 8}, {"Ål", 8}, {"Bo", 8}, {"Sam", 12},
        {"Noor", 12}, {"Daan", 12}, {"Lotte", 12}, {"Tim", 12},
    };
    return s;
}
