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
