#include "right_on_time_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"

#include <cstdlib>

RightOnTime_Minigame::RightOnTime_Minigame(Game *game) : RoundMiniGame(game, 100 MILLISECONDS) {
    max_rounds = 3;
    round_result_duration = 5 SECONDS;
    result_duration = 5 SECONDS;

    // Drawn target, fadeout, target, fadeout, ... (the order the scenarios' seed depends on)
    int target_1 = pp::random_int(11, 14) SECONDS;                     // between 11 and 14 seconds
    int fadeout_1 = target_1 - (pp::random_int(5, 7) SECONDS);          // 5 to 7 seconds before the target
    int target_2 = pp::random_int(11, 15) SECONDS;                     // between 11 and 15 seconds
    int fadeout_2 = target_2 - (pp::random_int(4, 6) SECONDS);          // 4 to 6 seconds before the target
    int target_3 = pp::random_int(12, 16) SECONDS;                     // between 12 and 16 seconds
    int fadeout_3 = target_3 - (pp::random_int(4, 5) SECONDS);          // 4 to 5 seconds before the target
    targets = {{target_1, fadeout_1}, {target_2, fadeout_2}, {target_3, fadeout_3}};
}

int RightOnTime_Minigame::current_target() const {
    return current_round >= 1 && current_round <= (int)targets.size() ? targets[current_round - 1].target : 0;
}

void RightOnTime_Minigame::on_round_start(int round) {
    elapsed = 0;
    // The round ends 10 s after the target: its length would give the target away
    countdown.start_hidden(target().target + 10 SECONDS);
}

void RightOnTime_Minigame::on_round_tick(int dt) {
    elapsed += dt;
    send_play_data();
}

void RightOnTime_Minigame::process_round_input(const MiniGamePayloadType *payload, Client *from) {
    if (payload->gamestatetype() != GameStateType_RightOnTime) return;
    auto input = payload->gamestatepayload_as_RightOnTimePayload();
    // Only players that were there at the start play: ignore anyone else
    RightOnTime_Player* player = find_player(from);
    // First submission wins: a duplicate or late tap can't overwrite a recorded time
    if (input == nullptr || player == nullptr || player->submitted) return;

    player->diffs[current_round - 1] = static_cast<int>(input->time()) - target().target;
    submit(*player);
}

void RightOnTime_Minigame::on_round_end(int round) {
    for (auto& [id, player] : players) {
        // Not stopped: it costs the whole target
        player.missed[round - 1] = !player.submitted;
        if (!player.submitted) player.diffs[round - 1] = target().target;
        player.total_diff = 0;
        for (int r = 0; r < round; r++) player.total_diff += std::abs(player.diffs[r]);
    }
}

// The play screen, to the host and every player
void RightOnTime_Minigame::send_play_data() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<flatbuffers::String>> submitted_players;
    for (auto& [id, player] : players) {
        if (player.submitted) submitted_players.push_back(builder.CreateString(player.client->name));
    }
    auto submitted_players_vector = builder.CreateVector(submitted_players);

    auto payload = CreateRightOnTimePayload(builder, current_round, target().target, elapsed, elapsed > target().fadeout,
                                            submitted_players_vector);
    send([this](Client* c) { return is_host_or_player(c); }, builder, payload);
}

// To the host only: the players see their own time on their phone
void RightOnTime_Minigame::send_round_result() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBRightOnTimeRoundResultPair>> results;
    for (auto& [id, player] : players) {
        auto name = builder.CreateString(player.client->name);
        results.push_back(CreateFBRightOnTimeRoundResultPair(builder, name, player.diffs[current_round - 1]));
    }
    auto results_vector = builder.CreateVector(results);

    auto payload = CreateRightOnTimeRoundResultPayload(builder, current_round, target().target, results_vector);
    send([this](Client* c) { return c == host(); }, builder, payload);
}

void RightOnTime_Minigame::send_results() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBRightOnTimeResultPair>> results;
    for (auto& [client, placement] : getMinigameResult()) {
        const RightOnTime_Player* player = find_player(client);
        if (player == nullptr) continue;
        auto name = builder.CreateString(client->name);
        results.push_back(CreateFBRightOnTimeResultPair(builder, name, player->diffs[0], player->diffs[1], player->diffs[2],
                                                        player->total_diff, player->missed[0], player->missed[1],
                                                        player->missed[2]));
    }
    auto results_vector = builder.CreateVector(results);

    auto payload = CreateRightOnTimeResultPayload(builder, results_vector);
    send([this](Client* c) { return is_host_or_player(c); }, builder, payload);
}

// Lowest total_diff first; players with the same total_diff share a placement
bool RightOnTime_Minigame::ranks_before(const RightOnTime_Player& a, const RightOnTime_Player& b) const {
    return a.total_diff < b.total_diff;
}
