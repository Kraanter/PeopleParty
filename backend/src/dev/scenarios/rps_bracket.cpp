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
// so no match ties by itself, whatever the seed pairs. Except the match of the bot named `tie`
// (if any): both its players send ROCK, a tie, and the match is replayed. Sent only while the bot
// has a seated opponent.
ScenarioInput lower_index_wins(int player, int at, std::string tie = "") {
    auto opponent = [](const ScenarioContext& ctx) {
        return static_cast<RPSBracket_MiniGame&>(ctx.minigame).current_opponent(&ctx.bot);
    };
    return {.player = player,
            .at = at,
            .build = build_payload<RPSBracketPlayerInputPayload>([opponent, tie](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
                const Client* other = opponent(ctx);
                if (!tie.empty() && (ctx.bot.name == tie || (other != nullptr && other->name == tie))) {
                    return CreateRPSBracketPlayerInputPayload(b, FB_RPSChoice_ROCK);
                }
                bool wins = other == nullptr || ctx.bot.client_id < other->client_id;
                return CreateRPSBracketPlayerInputPayload(b, wins ? FB_RPSChoice_PAPER : FB_RPSChoice_ROCK);
            }),
            .times = [opponent](const ScenarioContext& ctx) { return opponent(ctx) != nullptr ? 1 : 0; }};
}

}  // namespace rps_bracket

// A 16-player bracket, 4 rounds. Matches are decided on 500 ms ticks, 1 s apart (+600 → the +1000
// tick, and so on); the lower roster index wins every match it plays. Two matches finish late, so
// the placements must follow the round each player went out in, not the order they went out:
// - Lotte's (#15) round-1 match ties at +600 and is replayed at +1600, decided on the same tick as
//   the round-2 matches;
// - Tim (#16) never plays, so his round-1 match is decided only at its 12 s timeout, after the
//   other half of the bracket has finished rounds 2 and 3. The inputs from +12 600 play his half
//   out, and the last falls due before the final ends the game.
// Lotte's opponent is WWWWWWWWWWWWWWWW (seed 2026), who wins the replay and the whole bracket.
Scenario rps_bracket_crowd() {
    Scenario s;
    s.name = "rps_bracket_crowd";
    s.game = "rps_bracket";
    s.seed = 2026;
    s.players = crowd_players(16);
    const int idle = 15;
    for (int at : {600, 1600, 2600, 3600, 12600, 13600, 14600}) {
        for (int player = 0; player < 16; player++) {
            if (player == idle) continue;
            s.inputs.push_back(rps_bracket::lower_index_wins(player, at, at == 600 ? "Lotte" : ""));
        }
    }
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"Maximilian Jr. 3", 2}, {"李小龍", 3}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 3},
        {"محمد", 5}, {"Anne-Sophie vd B", 5}, {"Bo", 5}, {"O'Brien", 5},
        {"Sam", 9}, {"Noor", 9}, {"Zoë 🎉", 9}, {"Ål", 9},
        {"Daan", 9}, {"Jérôme Lefèvre", 9}, {"Lotte", 9}, {"Tim", 9},
    };
    return s;
}
