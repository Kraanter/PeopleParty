#include "scenarios.h"

#include "../../minigames/unscrambled/unscrambled_mini_game.h"

namespace unscrambled {

// Picks the right word (an index into the round's 5 words), or a wrong one
BuildPayload guess(bool correct) {
    return build_payload<UnscrambledPlayerInputPayload>([correct](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
        int answer = static_cast<Unscrambled_MiniGame&>(ctx.minigame).correct_guess();
        return CreateUnscrambledPlayerInputPayload(b, (int16_t)(correct ? answer : (answer + 1) % 5));
    });
}

}  // namespace unscrambled

// 4 rounds of 20 s. Ann and Bob answer right every round, Ann faster (score ties, time decides).
// Cat is right in rounds 1–2 only, Dan never answers (so no round ends early).
Scenario unscrambled_basic() {
    Scenario s;
    s.name = "unscrambled_basic";
    s.game = "unscrambled";
    s.seed = 2026;
    s.any_seed = true;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    for (int round : {1, 2, 3, 4}) {
        s.inputs.push_back({.player = 0, .round = round, .at = 3000, .build = unscrambled::guess(true)});
        s.inputs.push_back({.player = 1, .round = round, .at = 6000, .build = unscrambled::guess(true)});
        s.inputs.push_back({.player = 2, .round = round, .at = 4000, .build = unscrambled::guess(round <= 2)});
    }
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}
