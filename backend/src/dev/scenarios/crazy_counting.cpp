#include "scenarios.h"

#include <algorithm>

#include "../../minigames/crazy_counting/crazycounting_mini_game.h"

namespace crazy_counting {

BuildPayload press(Input input) {
    return build_payload<CrazyCountingPlayerInputPayload>([input](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateCrazyCountingPlayerInputPayload(b, input);
    });
}

// Presses Increase until the count is `offset` away from the real number of hats (from 0)
ScenarioInput count_to(int player, int at, int offset) {
    return {.player = player, .at = at, .build = press(Input_Increase), .times = [offset](const ScenarioContext& ctx) {
        return std::max(0, static_cast<CrazyCounting_MiniGame&>(ctx.minigame).target_count() + offset);
    }};
}

ScenarioInput submit(int player, int at) {
    return {.player = player, .at = at, .build = press(Input_Submit)};
}

}  // namespace crazy_counting

// Closest count first, then submitted before not, then the earliest last change. Ann and Bob both
// count exactly and submit, Ann first; Cat is 2 off; Dan is 3 off and never submits (so the game
// runs its full 30 s).
Scenario crazy_counting_basic() {
    Scenario s;
    s.name = "crazy_counting_basic";
    s.game = "crazy_counting";
    s.seed = 2026;
    s.any_seed = true;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.inputs = {
        crazy_counting::count_to(0, 2000, 0),
        crazy_counting::count_to(1, 2000, 0),
        crazy_counting::count_to(2, 3000, 2),
        crazy_counting::count_to(3, 3000, -3),
        crazy_counting::submit(0, 5000),
        crazy_counting::submit(2, 6000),
        crazy_counting::submit(1, 8000),
    };
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}
