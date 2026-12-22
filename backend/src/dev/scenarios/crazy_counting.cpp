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
// count exactly and submit, Ann first; Cat is 2 over; Dan is 3 over (over, so the count can't clamp
// at 0 for any seed) and submits last. Everyone submits, so the game ends early: the host's last
// frame names all four (the crowd keeps idle players for the timeout).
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
        crazy_counting::count_to(3, 3000, 3),
        crazy_counting::submit(0, 5000),
        crazy_counting::submit(2, 6000),
        crazy_counting::submit(1, 8000),
        crazy_counting::submit(3, 9000),
    };
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}

// 16 bots, ranked by distance to the real count, then submitted before not, then the earliest last
// change (a submit counts as one):
//   #1–4    exact, submitted in roster order
//   #5–8    1 off; #5 and #6 submit together and tie
//   #9–12   2–4 off, submitted
//   #13     exact but never submits (beats everyone 1 or more off)
//   #14     3 off, never submits
//   #15–16  never press anything (the whole count off), tie last
// Someone never submits, so the game runs its full 30 s.
Scenario crazy_counting_crowd() {
    Scenario s;
    s.name = "crazy_counting_crowd";
    s.game = "crazy_counting";
    s.seed = 2026;
    s.any_seed = true;
    s.players = crowd_players(16);
    const int offset[] = {0, 0, 0, 0, 1, -1, 1, -1, 2, -3, 4, -2, 0, 3};
    const int submit_at[] = {5000, 5500, 6000, 6500, 7000, 7000, 7500, 8000, 8500, 9000, 9500, 10000, -1, -1};
    for (int player = 0; player < 14; player++) {
        s.inputs.push_back(crazy_counting::count_to(player, 2000 + 100 * (player / 4), offset[player]));
        if (submit_at[player] >= 0) s.inputs.push_back(crazy_counting::submit(player, submit_at[player]));
    }
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 2}, {"Maximilian Jr. 3", 3}, {"Anne-Sophie vd B", 4},
        {"Noor", 5}, {"Jérôme Lefèvre", 6}, {"Zoë 🎉", 6}, {"李小龍", 8},
        {"محمد", 9}, {"O'Brien", 10}, {"Sam", 11}, {"Ål", 12},
        {"Daan", 13}, {"Bo", 14}, {"Lotte", 15}, {"Tim", 15},
    };
    return s;
}
