//
// Created by itssiem on 5/31/24.
//

#include "launch_party_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

LaunchParty_Minigame::LaunchParty_Minigame(Game *game) : MiniGame(game, 100 MILLISECONDS) {
    result_duration = 10 SECONDS;
}

void LaunchParty_Minigame::on_start() {
    start_round();
}

// A practice round, then the real one (was start_minigame)
void LaunchParty_Minigame::start_round() {
    phase = 0;
    lights_time = 4 SECONDS;
    wait_time = 5 SECONDS;
    wait_for_green_time = pp::random_int(1500 MILLISECONDS, 4 SECONDS);
    countdown.start(4 SECONDS);

    if (practice_round) {
        for (Client* client : MiniGame::players()) {
            players[client].reaction_time = -10000;
        }
    } else {
        // resets the player ui
        for (auto &player : players) {
            player.second.reaction_time = -10000;
            send_player_data(player.first);
        }
    }
}

void LaunchParty_Minigame::on_tick(int delta_time) {
    if (phase == 0) {
        lights_time -= delta_time;

        send_lights((4 SECONDS - lights_time) / 1000);

        if (lights_time <= 0) {
            phase = 1;
            // the wait for green is random: its length stays secret
            countdown.start_hidden(wait_for_green_time);
            reaction_time = game->clock_ms();
            send_lights(4);
        }
    } else if (phase == 1) {
        wait_for_green_time -= delta_time;
        send_lights(4);

        if (wait_for_green_time <= 0) {
            // start the green timer first, so the green-light message carries it
            countdown.start(5 SECONDS);
            send_lights(5);
            reaction_time = game->clock_ms();
            phase = 2;
        }
    } else if (phase == 2) {
        wait_time -= delta_time;

        if (wait_time <= 0) {
            for (auto &player : players) {
                if (player.second.reaction_time == -10000) {
                    player.second.reaction_time = 10 SECONDS;
                }
            }

            if (!practice_round) {
                end_game();
                return;
            }

            // the practice round's result, then the real round
            phase = 3;
            practice_result_time = 5 SECONDS;
            countdown.start(5 SECONDS);
            send_results();
        }
    } else if (phase == 3) {
        practice_result_time -= delta_time;

        if (practice_result_time <= 0) {
            practice_round = false;
            start_round();
        }
    }
}

void LaunchParty_Minigame::send_results() {
    Client* host_client = host();
    if (host_client) send_result_data(host_client->client_id);
    for (auto &player : players) {
        send_result_data(player.first->client_id);
    }
}

void LaunchParty_Minigame::process_input(const MiniGamePayloadType *payload, Client *from) {
    auto it = players.find(from);
    if (it == players.end()) return;  // not playing (the host, or a late joiner)
    LaunchParty_Player_Data &player = it->second;

    if (player.reaction_time != -10000) {
        return;
    }
    switch(payload->gamestatetype()) {
        case GameStateType_LaunchPartyPlayerInput: {
            auto input = payload->gamestatepayload_as_LaunchPartyPlayerInputPayload();

            // to calculate the network delay
            if (phase == 1 && !input->pressed()) {
                player.lag_time = static_cast<int>(game->clock_ms() - reaction_time);
            }

            if (input->pressed()) {
                if (phase == 0 || phase == 1) {
                    player.reaction_time = -wait_for_green_time;
                    send_player_data(from);
                    player.reaction_time = 5 SECONDS + wait_for_green_time;
                }
                if (phase == 2) {
                    int difference_ms = static_cast<int>(game->clock_ms() - reaction_time);

                    player.reaction_time = difference_ms - player.lag_time;
                    send_player_data(from);
                }
            }
        }
    }
}

// The lights to the host and every player
void LaunchParty_Minigame::send_lights(int lights_on) {
    Client* host_client = host();
    if (host_client) send_lights_data(host_client->client_id, lights_on);
    for (auto &player : players) {
        send_lights_data(player.first->client_id, lights_on);
    }
}

void LaunchParty_Minigame::send_lights_data(int client_id, int lights_on) {
    flatbuffers::FlatBufferBuilder builder;

    auto payload = CreateLaunchPartyLightsPayload(builder, practice_round, lights_on);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_LaunchPartyLights,
                                                      GameStatePayload_LaunchPartyLightsPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void LaunchParty_Minigame::send_player_data(Client *player) {
    flatbuffers::FlatBufferBuilder builder;

    int time = players[player].reaction_time;

    auto payload = CreateLaunchPartyPlayerTimePayload(builder, time);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_LaunchPartyPlayerTime,
                                                      GameStatePayload_LaunchPartyPlayerTimePayload, payload.Union());

    game->party->send_gamestate([player](Client* client) { return client->client_id == player->client_id; }, builder, gameStatePayload.Union());
}

void LaunchParty_Minigame::send_result_data(int client_id) {
    flatbuffers::FlatBufferBuilder builder;


    std::vector<flatbuffers::Offset<FBLaunchPartyResultPair>> results;
    for (auto &player : getMinigameResult()) {
        auto result = CreateFBLaunchPartyResultPair(builder, builder.CreateString(player.first->name), players[player.first].reaction_time);
        results.push_back(result);
    }
    auto resultsPayload = builder.CreateVector(results);

    auto payload = CreateLaunchPartyResultPayload(builder, resultsPayload);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_LaunchPartyResult,
                                                      GameStatePayload_LaunchPartyResultPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}


std::vector<std::pair<Client *, int>> LaunchParty_Minigame::getMinigameResult() {
    // fastest reaction_time first, equal times share a placement
    std::vector<std::pair<Client*, LaunchParty_Player_Data>> entries(players.begin(), players.end());
    return rank_by(entries,
                   [](const auto& entry) { return entry.first; },
                   [](const auto& a, const auto& b) { return a.second.reaction_time < b.second.reaction_time; });
}

