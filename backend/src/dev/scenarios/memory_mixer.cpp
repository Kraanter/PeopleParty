#include "scenarios.h"

#include "../../minigames/memory_mixer/memorymixer_mini_game.h"

namespace memory_mixer {

// Taps a cell that holds this round's symbol, or one that doesn't
BuildPayload guess(bool correct) {
    return build_payload<MemoryMixerPlayerInputPayload>([correct](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
        auto& game = static_cast<MemoryMixer_MiniGame&>(ctx.minigame);
        for (int x = 0; x < 5; x++) {
            for (int y = 0; y < 5; y++) {
                if (game.is_target_cell(x, y) == correct) return CreateMemoryMixerPlayerInputPayload(b, (int16_t)x, (int16_t)y);
            }
        }
        return CreateMemoryMixerPlayerInputPayload(b, 0, 0);
    });
}

}  // namespace memory_mixer

// Elimination: memorise 15 s, then guess (10 s, ends early once every active player guessed). The
// guesses go 16 s into each round. Dan is wrong in round 1, Cat in round 2, Bob in round 3, and Ann
// is always right, so she is the last one left. Eliminated bots send nothing.
Scenario memory_mixer_basic() {
    Scenario s;
    s.name = "memory_mixer_basic";
    s.game = "memory_mixer";
    s.seed = 2026;
    s.any_seed = true;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    for (int round : {1, 2, 3}) {
        s.inputs.push_back({.player = 0, .round = round, .at = 16000, .build = memory_mixer::guess(true)});
        s.inputs.push_back({.player = 1, .round = round, .at = 16000, .build = memory_mixer::guess(round < 3)});
        if (round <= 2) s.inputs.push_back({.player = 2, .round = round, .at = 16000, .build = memory_mixer::guess(round < 2)});
        if (round <= 1) s.inputs.push_back({.player = 3, .round = round, .at = 16000, .build = memory_mixer::guess(false)});
    }
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}

// 16 bots, elimination; guesses 16 s into each round. The round each bot goes out in: #15–16 never
// pick (round 1), #13–14 wrong in round 1, #9–12 in round 2, #6–8 in round 3, #4–5 in round 4,
// #2–3 in round 5; #1 is always right and is left alone. Rounds 4 and 5 use the harder
// difficulty (6 and 7 symbols).
Scenario memory_mixer_crowd() {
    Scenario s;
    s.name = "memory_mixer_crowd";
    s.game = "memory_mixer";
    s.seed = 2026;
    s.any_seed = true;
    s.players = crowd_players(16);
    const int out_in_round[] = {0, 5, 5, 4, 4, 3, 3, 3, 2, 2, 2, 2, 1, 1};
    for (int round = 1; round <= 5; round++) {
        for (int player = 0; player < 14; player++) {
            int out = out_in_round[player];
            if (out != 0 && out < round) continue;
            s.inputs.push_back({.player = player, .round = round, .at = 16000, .build = memory_mixer::guess(out != round)});
        }
    }
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 2}, {"Maximilian Jr. 3", 2}, {"Anne-Sophie vd B", 4},
        {"Jérôme Lefèvre", 4}, {"Zoë 🎉", 6}, {"李小龍", 6}, {"محمد", 6},
        {"O'Brien", 9}, {"Ål", 9}, {"Bo", 9}, {"Sam", 9},
        {"Lotte", 13}, {"Tim", 13}, {"Noor", 13}, {"Daan", 13},
    };
    return s;
}
