#include "scenarios.h"

#include "../../minigames/right_on_time/right_on_time_mini_game.h"

namespace right_on_time {

// Stops the clock `offset` ms from this round's target. The server scores the time the phone
// reports, so the bot reports target + offset.
BuildPayload stop_at(int offset) {
    return build_payload<RightOnTimePayload>([offset](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
        auto& game = static_cast<RightOnTime_Minigame&>(ctx.minigame);
        return CreateRightOnTimePayload(b, 0, 0, game.current_target() + offset);
    });
}

}  // namespace right_on_time

// 3 rounds; each submission is sent 1 s into its round. Totals: Ann 300, Bob 1200, Cat 2700. Dan
// misses round 2, which costs that round's whole target (11–15 s), so he is last. Rounds where
// everyone submitted end early, which round anchoring absorbs.
Scenario right_on_time_basic() {
    Scenario s;
    s.name = "right_on_time_basic";
    s.game = "right_on_time";
    s.seed = 2026;
    s.any_seed = true;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    for (int round : {1, 2, 3}) {
        s.inputs.push_back({.player = 0, .round = round, .at = 1000, .build = right_on_time::stop_at(100)});
        s.inputs.push_back({.player = 1, .round = round, .at = 1000, .build = right_on_time::stop_at(400)});
        s.inputs.push_back({.player = 2, .round = round, .at = 1000, .build = right_on_time::stop_at(-900)});
        if (round != 2) {
            s.inputs.push_back({.player = 3, .round = round, .at = 1000, .build = right_on_time::stop_at(1500)});
        }
    }
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}
