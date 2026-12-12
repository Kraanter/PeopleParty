#include "right_on_time_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

// 100 ms: the all-submitted check `(time + 500) % 1000 == 0` needs `time` to land on every x500 ms
RightOnTime_Minigame::RightOnTime_Minigame(Game *game) : MiniGame(game, 100 MILLISECONDS) {
    result_duration = 5 SECONDS;

    target = new RightOnTime_Minigame_Target();
    target->round_1_target = pp::random_int(11, 14) SECONDS; // between 11 and 14 seconds
    target->round_1_fadeout = target->round_1_target - (pp::random_int(5, 7) SECONDS); // between 5 and 7 seconds before target

    target->round_2_target = pp::random_int(11, 15) SECONDS; // between 11 and 15 seconds
    target->round_2_fadeout = target->round_2_target - (pp::random_int(4, 6) SECONDS); // between 4 and 6 seconds before target

    target->round_3_target = pp::random_int(12, 16) SECONDS; // between 12 and 16 seconds
    target->round_3_fadeout = target->round_3_target - (pp::random_int(4, 5) SECONDS); // between 4 and 5 seconds before target
}

RightOnTime_Minigame::~RightOnTime_Minigame() {
    delete target;
}

int RightOnTime_Minigame::current_target() const {
    switch (current_round) {
        case 1: return target->round_1_target;
        case 2: return target->round_2_target;
        case 3: return target->round_3_target;
        default: return 0;
    }
}

void RightOnTime_Minigame::on_start() {
    // The play phase has no public countdown (the target time is the answer): the base stopped it
    time = 0;
    current_round = 1;
    current_phase = 0;

    for (auto client : game->get_clients()) {
        if (!client->isHost) {
            players[client].round_1_diff = 0;
            players[client].round_2_diff = 0;
            players[client].round_3_diff = 0;
            players[client].total_diff = 0;
            players[client].round_1_submitted = false;
            players[client].round_2_submitted = false;
            players[client].round_3_submitted = false;
        }
    }
}

void RightOnTime_Minigame::on_tick(int delta_time) {
    time += delta_time;

    if ((time + 500) % 1000 == 0) {
        bool all_submitted = true;

        for (auto &player : players) {
            bool player_submitted = current_round == 1 ? player.second.round_1_submitted : current_round == 2 ? player.second.round_2_submitted : player.second.round_3_submitted;
            if (!player_submitted) {
                all_submitted = false;
                break;
            }
        }

        if (all_submitted) { 
            // stop the round
            time += 30 SECONDS;
        }
    }

    if (current_round == 1 && time >= target->round_1_target + 10 SECONDS) {
        if (current_phase == 0) {
            current_phase = 1;
            countdown.start(5 SECONDS);
            handle_not_pressed(current_round, target->round_1_target);
            // send round result only to host
            if (Client* host_client = host()) {
                send_round_result_data(host_client->client_id);
            }
        } else {
            result_time -= delta_time;
            if (result_time <= 0) {
                current_round++;
                current_phase = 0;
                time = 0;
                result_time = 5 SECONDS;
                countdown.stop();
            }
        }
    }
    else if (current_round == 2 && time >= target->round_2_target + 10 SECONDS) {
        if (current_phase == 0) {
            current_phase = 1;
            countdown.start(5 SECONDS);
            handle_not_pressed(current_round, target->round_2_target);
            // send round result only to host
            if (Client* host_client = host()) {
                send_round_result_data(host_client->client_id);
            }
        } else {
            result_time -= delta_time;
            if (result_time <= 0) {
                current_round++;
                current_phase = 0;
                time = 0;
                result_time = 5 SECONDS;
                countdown.stop();
            }
        }
    }
    else if (current_round == 3 && time >= target->round_3_target + 10 SECONDS) {
        if (current_phase == 0) {
            current_phase = 1;
            countdown.start(5 SECONDS);
            handle_not_pressed(current_round, target->round_3_target);
            // send round result only to host
            if (Client* host_client = host()) {
                send_round_result_data(host_client->client_id);
            }
        } else {
            result_time -= delta_time;
            if (result_time <= 0) {
                current_round++;
                current_phase = 0;
                time = 0;
                result_time = 5 SECONDS;
                countdown.stop();
            }
        }
    }
    else if (current_round == 4) {
        // calculate all the players total_diff
        for (auto &player : players) {
            player.second.total_diff = abs(player.second.round_1_diff) + abs(player.second.round_2_diff) + abs(player.second.round_3_diff);
        }
        end_game();
        return;
    }
    else {
        // send minigame data
        int round_target = current_round == 1 ? target->round_1_target : current_round == 2 ? target->round_2_target : target->round_3_target;
        bool round_fadeout = current_round == 1 && time > target->round_1_fadeout ? true : current_round == 2 && time > target->round_2_fadeout ? true : current_round == 3 && time > target->round_3_fadeout ? true : false;

        if (Client* host_client = host()) {
            send_payload_data(host_client->client_id, round_target, round_fadeout);
        }
        for (auto &player : players) {
            send_payload_data(player.first->client_id, round_target, round_fadeout);
        }
    }
}

void RightOnTime_Minigame::handle_not_pressed(int round, int round_target) {
    for (auto &player : players) {
        if (round == 1 && !player.second.round_1_submitted) {
            player.second.round_1_diff = round_target;
            player.second.round_1_submitted = true;
        }
        else if (round == 2 && !player.second.round_2_submitted) {
            player.second.round_2_diff = round_target;
            player.second.round_2_submitted = true;
        }
        else if (round == 3 && !player.second.round_3_submitted) {
            player.second.round_3_diff = round_target;
            player.second.round_3_submitted = true;
        }
    }
}

void RightOnTime_Minigame::process_input(const MiniGamePayloadType *payload, Client *from) {
    switch(payload->gamestatetype()) {
        case GameStateType_RightOnTime: {
            auto input = payload->gamestatepayload_as_RightOnTimePayload();
            // Only players that were there at the start play: ignore anyone else
            auto it = players.find(from);
            if (input == nullptr || it == players.end()) return;
            RightOnTime_Minigame_Player_Data &player = it->second;

            // First submission wins: ignore duplicate/late taps for a round that's
            // already recorded, so a client-side race can't silently overwrite a
            // good time with a worse one.
            if (current_phase == 0) {
                if (current_round == 1 && !player.round_1_submitted) {
                    player.round_1_diff = input->time() - target->round_1_target;
                    player.round_1_submitted = true;
                }
                else if (current_round == 2 && !player.round_2_submitted) {
                    player.round_2_diff = input->time() - target->round_2_target;
                    player.round_2_submitted = true;
                }
                else if (current_round == 3 && !player.round_3_submitted) {
                    player.round_3_diff = input->time() - target->round_3_target;
                    player.round_3_submitted = true;
                }
            }
        }
    }
}

void RightOnTime_Minigame::send_payload_data(int client_id, int round_target, bool round_fadeout) {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<flatbuffers::String>> submitted_players;
    for (auto &player : players) {
        bool player_submitted = current_round == 1 ? player.second.round_1_submitted : current_round == 2 ? player.second.round_2_submitted : player.second.round_3_submitted;
        if (player_submitted) {
            submitted_players.push_back(builder.CreateString(player.first->name));
        }
    }
    auto submitted_players_vector = builder.CreateVector(submitted_players);

    auto payload = CreateRightOnTimePayload(builder, current_round, round_target, time, round_fadeout, submitted_players_vector);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_RightOnTime,
                                                      GameStatePayload_RightOnTimePayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void RightOnTime_Minigame::send_round_result_data(int client_id) {
    flatbuffers::FlatBufferBuilder builder;

    int round_target = current_round == 1 ? target->round_1_target : current_round == 2 ? target->round_2_target : target->round_3_target;

    std::vector<flatbuffers::Offset<FBRightOnTimeRoundResultPair>> results;
    for (auto &player : players) {
        int round_diff = current_round == 1 ? player.second.round_1_diff : current_round == 2 ? player.second.round_2_diff : player.second.round_3_diff;
        auto result = CreateFBRightOnTimeRoundResultPair(builder, builder.CreateString(player.first->name), round_diff);
        results.push_back(result);
    }

    auto resultsPayload = builder.CreateVector(results);

    auto payload = CreateRightOnTimeRoundResultPayload(builder, current_round, round_target, resultsPayload);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_RightOnTimeRoundResult,
                                                      GameStatePayload_RightOnTimeRoundResultPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void RightOnTime_Minigame::send_results() {
    if (Client* host_client = host()) {
        send_result_data(host_client->client_id);
    }
    for (auto &player : players) {
        send_result_data(player.first->client_id);
    }
}

void RightOnTime_Minigame::send_result_data(int client_id) {
    flatbuffers::FlatBufferBuilder builder;


    std::vector<flatbuffers::Offset<FBRightOnTimeResultPair>> results;
    for (auto &player : getMinigameResult()) {
        auto result = CreateFBRightOnTimeResultPair(builder, builder.CreateString(player.first->name), players[player.first].round_1_diff, players[player.first].round_2_diff, players[player.first].round_3_diff, players[player.first].total_diff);
        results.push_back(result);
    }
    auto resultsPayload = builder.CreateVector(results);

    auto payload = CreateRightOnTimeResultPayload(builder, resultsPayload);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_RightOnTimeResult,
                                                      GameStatePayload_RightOnTimeResultPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

std::vector<std::pair<Client *, int>> RightOnTime_Minigame::getMinigameResult() {
    // Lowest total_diff first; players with the same total_diff share a placement
    std::vector<std::pair<Client*, RightOnTime_Minigame_Player_Data>> items(players.begin(), players.end());
    return rank_by(items,
                   [](const auto &item) { return item.first; },
                   [](const auto &a, const auto &b) { return a.second.total_diff < b.second.total_diff; });
}