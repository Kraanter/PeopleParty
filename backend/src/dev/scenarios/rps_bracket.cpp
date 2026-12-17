#include "scenarios.h"

#include "../../client.h"
#include "../../minigames/rps_bracket/rps_bracket_minigame.h"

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

namespace rps_bracket {

// The lower roster index wins every match (client ids rise in roster order): paper against rock,
// so no match ever ties, whatever the seed pairs. Sent only while the bot has a seated opponent.
ScenarioInput lower_index_wins(int player, int at) {
    auto opponent = [](const ScenarioContext& ctx) {
        return static_cast<RPSBracket_MiniGame&>(ctx.minigame).current_opponent(&ctx.bot);
    };
    return {.player = player,
            .at = at,
            .build = build_payload<RPSBracketPlayerInputPayload>([opponent](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
                const Client* other = opponent(ctx);
                bool wins = other == nullptr || ctx.bot.client_id < other->client_id;
                return CreateRPSBracketPlayerInputPayload(b, wins ? FB_RPSChoice_PAPER : FB_RPSChoice_ROCK);
            }),
            .times = [opponent](const ScenarioContext& ctx) { return opponent(ctx) != nullptr ? 1 : 0; }};
}

}  // namespace rps_bracket

// A 16-player bracket, 4 rounds, decided 1 s apart (+600 → the +1000 tick, and so on); #1 is
// champion, the rest is the seed's draw. Every bot plays: an idle bot's 12 s timeout would let a
// later round finish before an earlier one, which this game's placements don't handle
// (docs/known-bugs.md, the rps_bracket entry).
Scenario rps_bracket_crowd() {
    Scenario s;
    s.name = "rps_bracket_crowd";
    s.game = "rps_bracket";
    s.seed = 2026;
    s.players = crowd_players(16);
    for (int round = 0; round < 4; round++) {
        for (int player = 0; player < 16; player++) {
            s.inputs.push_back(rps_bracket::lower_index_wins(player, 600 + 1000 * round));
        }
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"Maximilian Jr. 3", 2}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 3}, {"李小龍", 3},
        {"O'Brien", 5}, {"Bo", 5}, {"Anne-Sophie vd B", 5}, {"محمد", 5},
        {"Jérôme Lefèvre", 9}, {"Tim", 9}, {"Lotte", 9}, {"Daan", 9},
        {"Ål", 9}, {"Zoë 🎉", 9}, {"Noor", 9}, {"Sam", 9},
    };
    return s;
}
