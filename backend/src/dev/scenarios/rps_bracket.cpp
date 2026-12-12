#include "scenarios.h"

namespace rps_bracket {

BuildPayload choose(FB_RPSChoice choice) {
    return build_payload<RPSBracketPlayerInputPayload>([choice](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateRPSBracketPlayerInputPayload(b, choice);
    });
}

}  // namespace rps_bracket

// A 4-player bracket, paired by the seed. Matches are decided on 500 ms ticks: the semi-final
// choices go in at +600 (decided at +1000), the final's at +1600 (decided at +2000; the losers'
// second choices have no match left and are ignored by the game).
Scenario rps_bracket_basic() {
    Scenario s;
    s.name = "rps_bracket_basic";
    s.game = "rps_bracket";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    const FB_RPSChoice semi[] = {FB_RPSChoice_ROCK, FB_RPSChoice_PAPER, FB_RPSChoice_SCISSORS, FB_RPSChoice_PAPER};
    // Only Bob and Dan would tie in the final, and they can't both reach it with these semi choices
    // unless the seed pairs them apart: change the seed with care
    const FB_RPSChoice final[] = {FB_RPSChoice_PAPER, FB_RPSChoice_SCISSORS, FB_RPSChoice_ROCK, FB_RPSChoice_SCISSORS};
    for (int player = 0; player < 4; player++) {
        s.inputs.push_back({.player = player, .at = 600, .build = rps_bracket::choose(semi[player])});
        s.inputs.push_back({.player = player, .at = 1600, .build = rps_bracket::choose(final[player])});
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {{"Cat", 1}, {"Dan", 2}, {"Bob", 3}, {"Ann", 3}};
    return s;
}
