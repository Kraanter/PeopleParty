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
