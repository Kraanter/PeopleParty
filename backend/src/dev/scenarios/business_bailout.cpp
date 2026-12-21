#include "scenarios.h"

namespace business_bailout {

BuildPayload bail() {
    return build_payload<BusinessBailoutPlayerInputPayload>([](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateBusinessBailoutPlayerInputPayload(b, true);
    });
}

}  // namespace business_bailout

// The crash comes 15–50 s in, so bails at 3, 6 and 9 s always land before it. The value at each
// bail comes from the seeded path, so the order of Ann, Bob and Cat is the seed's; Dan never bails
// (0) and is last.
Scenario business_bailout_basic() {
    Scenario s;
    s.name = "business_bailout_basic";
    s.game = "business_bailout";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.inputs = {
        {.player = 0, .at = 3000, .build = business_bailout::bail()},
        {.player = 1, .at = 6000, .build = business_bailout::bail()},
        {.player = 2, .at = 9000, .build = business_bailout::bail()},
    };
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {{"Cat", 1}, {"Bob", 2}, {"Ann", 3}, {"Dan", 4}};
    return s;
}

// 16 bots (docs/ui-requirements.md §2). Bots 1–12 bail in pairs, a pair on the same tick (so it
// ties), 1 s apart from 2 s on, the last pair first: #1 and #2 bail last, at 7 s. The crash comes
// 15 s in at the earliest, after every bail. Bots 13–16 never bail and tie last. The order of the
// pairs is the seed's path (with seed 2026 it rises, so later bails place higher).
Scenario business_bailout_crowd() {
    Scenario s;
    s.name = "business_bailout_crowd";
    s.game = "business_bailout";
    s.seed = 2026;
    s.players = crowd_players(16);
    for (int player = 0; player < 12; player++) {
        s.inputs.push_back({.player = player, .at = 7000 - 1000 * (player / 2), .build = business_bailout::bail()});
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 1}, {"Jérôme Lefèvre", 3}, {"Zoë 🎉", 3},
        {"Maximilian Jr. 3", 5}, {"Anne-Sophie vd B", 5}, {"李小龍", 7}, {"محمد", 7},
        {"O'Brien", 9}, {"Ål", 9}, {"Bo", 11}, {"Sam", 11},
        {"Noor", 13}, {"Daan", 13}, {"Lotte", 13}, {"Tim", 13},
    };
    return s;
}
