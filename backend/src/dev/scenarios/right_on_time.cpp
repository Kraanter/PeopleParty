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

// 16 bots, 3 rounds, each submission 1 s into its round. A missed round costs its whole target
// (11–16 s), more than any offset here, so the order holds for every seed.
//   #1       50 ms off every round
//   #2–12    i·100 ms off, alternating early and late; #7 is 500 off like #6, so they tie
//   #13, #14 100 ms off but miss round 2: they tie
//   #15, #16 never submit: they tie last
Scenario right_on_time_crowd() {
    Scenario s;
    s.name = "right_on_time_crowd";
    s.game = "right_on_time";
    s.seed = 2026;
    s.any_seed = true;
    s.players = crowd_players(16);
    for (int round : {1, 2, 3}) {
        for (int player = 0; player < 14; player++) {
            int off = player == 0 ? 50 : player == 6 ? 500 : player >= 12 ? 100 : 100 * player;
            if (player >= 12 && round == 2) continue;
            int sign = player % 2 == 0 ? 1 : -1;
            s.inputs.push_back({.player = player, .round = round, .at = 1000, .build = right_on_time::stop_at(sign * off)});
        }
    }
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 2}, {"Maximilian Jr. 3", 3}, {"Anne-Sophie vd B", 4},
        {"Jérôme Lefèvre", 5}, {"Zoë 🎉", 6}, {"李小龍", 6}, {"محمد", 8},
        {"O'Brien", 9}, {"Ål", 10}, {"Bo", 11}, {"Sam", 12},
        {"Noor", 13}, {"Daan", 13}, {"Lotte", 15}, {"Tim", 15},
    };
    return s;
}
