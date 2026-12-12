#include "memorymixer_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

MemoryMixer_MiniGame::MemoryMixer_MiniGame(Game* game) : MiniGame(game, 300 MILLISECONDS) {
    result_duration = 5 SECONDS;

    grid_size = 5;
    unique_symbols = 3;

    active_players = -1;
}

std::string MemoryMixer_MiniGame::get_display_name() {
    return "Memory Mixer";
}

std::string MemoryMixer_MiniGame::get_camel_case_name() {
    return "memoryMixer";
}

std::string MemoryMixer_MiniGame::get_description() {
    return "Click the correct icon on your phone to win!";
}

void MemoryMixer_MiniGame::create_grid() {
    target_card = MemoryMixer_card(pp::random_int(0, unique_symbols - 1));

    int correct_cards = 0;
    std::vector<MemoryMixer_card> card_list;

    for (int i = 0; i < unique_symbols; i++) {
        for (int j = 0; j < max_correct; j++) {
            card_list.push_back(MemoryMixer_card(i));
        }
    }

    while (card_list.size() < grid_size * grid_size) {
        int rnd = pp::random_int(0, unique_symbols - 1);
        while(rnd == target_card) {
            rnd = pp::random_int(0, unique_symbols - 1);
        }
        card_list.push_back(MemoryMixer_card(rnd));
    }

    pp::shuffle(std::begin(card_list), std::end(card_list));
    
    grid = std::vector<std::vector<MemoryMixer_card>>(grid_size, std::vector<MemoryMixer_card>(grid_size));
    for (int i = 0; i < grid_size; i++) {
        for (int j = 0; j < grid_size; j++) {
            grid[i][j] = card_list[i * 5 + j];
        }
    }
}

void MemoryMixer_MiniGame::set_round_difficulty(int current_round, double amount_of_players) {
    // max 100% of players can go to round 2
    // max 75% of players to round 3
    // max 75% of players to round 4
    // max 50% of players to round 5
    // max 25% of players to round 6
    if (current_round == 1) {
        unique_symbols = 3;
    } else if (current_round == 2) {
        unique_symbols = 4;
    } else if (current_round == 3) {
        unique_symbols = 5;
    } else if (current_round == 4) {
        unique_symbols = 6;
    } else if (current_round >= 5) {
        unique_symbols = 7;
    }

    max_correct = (grid_size * grid_size) / unique_symbols;

    if (amount_of_players > (max_correct / unique_symbols)) {
        max_on_card = std::ceil(amount_of_players / (max_correct / unique_symbols));
        if (max_on_card < 1) {
            max_on_card = 1;
        }
        
    } else {
        max_on_card = 1;
    }

    if ((current_round == 1 || current_round == 2) && max_on_card < 2) {
        max_on_card = 2;
    }

    // for now 'remove' the max_on_card (removing this causes the round 4 break bug)
    max_on_card = 99;
}

void MemoryMixer_MiniGame::on_start() {
    remaining_time = memorise_time;
    round = 1;
    mini_game_phase = 0;
    countdown.start(memorise_time);

    for (Client* client : game->get_clients()) {
        if (client->isHost) {
            continue;
        }
        players.emplace(client->client_id, MemoryMixer_Player(client));
    }

    active_players = players.size();
    set_round_difficulty(round, players.size());

    create_grid();
}

void MemoryMixer_MiniGame::send_results() {
    if (Client* host_client = host()) {
        send_results(host_client->client_id);
    }
    for (auto& [_, player] : players)
    {
        send_results(player.client_id);
    }
}

void MemoryMixer_MiniGame::send_round_result(int client_id, std::vector<std::string> wrong_names, std::vector<std::string> correct_names) {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<flatbuffers::String>> correct_names_buffer;
    std::vector<flatbuffers::Offset<flatbuffers::String>> wrong_names_buffer;

    for (std::string name : correct_names) {
        correct_names_buffer.push_back(builder.CreateString(name));
    }
    for (std::string name : wrong_names) {
        wrong_names_buffer.push_back(builder.CreateString(name));
    }

    auto correct_names_vector = builder.CreateVector(correct_names_buffer);
    auto wrong_names_vector = builder.CreateVector(wrong_names_buffer);

    auto payload = CreateMemoryMixerRoundResultPayload(builder, round, correct_names_vector, wrong_names_vector);

    auto miniGame = builder.CreateString(get_camel_case_name());

    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_MemoryMixerRoundResult,
                                                      GameStatePayload_MemoryMixerRoundResultPayload, payload.Union());


    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void MemoryMixer_MiniGame::next_round() {
    mini_game_phase = 0;
    remaining_time = memorise_time;
    countdown.start(round_results_time);

    // calculate round score
    std::vector<std::string> correct_names_buffer;
    std::vector<std::string> wrong_names_buffer;

    for (auto& [_, player] : players) {
        if (player.eliminated) {
            continue;
        }
        if (player.submitted_x == -1 || player.submitted_y == -1) {
            wrong_names_buffer.push_back(player.client->name);
            player.finished_round = round - 1;
            player.eliminated = true;
        } else if (grid[player.submitted_x][player.submitted_y] == target_card) {
            correct_names_buffer.push_back(player.client->name);
            player.finished_round = round;
        } else {
            wrong_names_buffer.push_back(player.client->name);
            player.finished_round = round - 1;
            player.eliminated = true;
        }
    }

    if (Client* host_client = host()) {
        send_round_result(host_client->client_id, wrong_names_buffer, correct_names_buffer);
    }
    for (auto& [_, player] : players) {
        send_round_result(player.client_id, wrong_names_buffer, correct_names_buffer);
    }

    int current_players = 0;
    for (auto& [_, player] : players) {
        player.submitted_x = -1;
        player.submitted_y = -1;
        send_player_submitted(player.client_id, false);
        if (!player.eliminated) {
            current_players++;
        }
    }
    active_players = current_players;

    // Show the round result first; on_tick() counts it down, then calls start_next_round()
    round_result_time_left = round_results_time;
}

void MemoryMixer_MiniGame::start_next_round() {
    if (active_players <= 1) {
        end_game();
        return;
    }

    round++;
    countdown.start(memorise_time);

    set_round_difficulty(round, active_players);

    create_grid();
}

void MemoryMixer_MiniGame::on_tick(int delta_time) {
    // The round result is showing: nothing to send, wait for the next round
    if (round_result_time_left > 0) {
        round_result_time_left -= delta_time;
        if (round_result_time_left <= 0) {
            start_next_round();
        }
        return;
    }

    remaining_time -= delta_time;

    // If all the players submitted, end the round
    if (mini_game_phase == 1) {
        bool all_submitted = true;
        for (auto& [_, player] : players) {
            if (!player.eliminated && !player.hasSubmitted()) {
                all_submitted = false;
                break;
            }
        }
        if (all_submitted) {
            remaining_time = 0;
        }
    }

    if (remaining_time <= 0) {
        if (mini_game_phase == 0) {
            mini_game_phase = 1;
            remaining_time = guess_time;
            countdown.start(guess_time);
        } else if (mini_game_phase == 1) {
            mini_game_phase = 2;
            remaining_time = 0;
            // The answer is shown for one tick, then the round result
            countdown.stop();
        } else if (mini_game_phase == 2) {
            next_round();
            return;
        }
    }

    Client* host_client = host();
    if (mini_game_phase == 0 || mini_game_phase == 1) {
        if (host_client != nullptr) {
            send_grid(host_client->client_id);
        }
        for (auto& [_, player] : players) {
            if (!player.eliminated) {
                send_grid(player.client_id);
            }
        }
    } else if (mini_game_phase == 2) {
        if (host_client != nullptr) {
            send_grid(host_client->client_id, true);
        }
        for (auto& [_, player] : players) {
            if (!player.eliminated) {
                send_grid(player.client_id, true);
            }
        }
    }
}

void MemoryMixer_MiniGame::send_grid(int client_id, bool highlight_correct) {
    if (mini_game_phase == 0 || mini_game_phase == 2) {
        flatbuffers::FlatBufferBuilder builder;

        auto gameStatePayload = build_grid(builder, mini_game_phase, false, highlight_correct);

        // Send payload to client
        game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
    } else if (mini_game_phase == 1) {
        Client* host_client = host();
        if (host_client != nullptr && host_client->client_id == client_id) {
            flatbuffers::FlatBufferBuilder builder;
            auto gameStatePayloadHost = build_grid(builder, mini_game_phase, true, highlight_correct);
            game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayloadHost.Union());
        } else {
            flatbuffers::FlatBufferBuilder builder;
            auto gameStatePayloadPlayer = build_grid(builder, mini_game_phase, false, highlight_correct);
            game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayloadPlayer.Union());
        }
    }
}

flatbuffers::Offset<MiniGamePayloadType> MemoryMixer_MiniGame::build_grid(flatbuffers::FlatBufferBuilder &builder, int phase, bool to_host, bool highlight_correct) {
    int local_grid_size = grid_size;

    if (phase == 1) {
        if (to_host) {
            local_grid_size = 1;
        }
    }

    std::vector<flatbuffers::Offset<MemoryMixerGridRow>> grid_row_buffer;
    for (int i = 0; i < local_grid_size; i++) {
        std::vector<flatbuffers::Offset<MemoryMixerGridCell>> grid_cell_buffer;
        for (int j = 0; j < local_grid_size; j++) {
            int amount = 0;
            for (auto& [_, player] : players) {
                if (player.submitted_x == i && player.submitted_y == j) {
                    amount++;
                }
            }

            MemoryMixerIconType icon;
            if (phase == 0 || phase == 2) {
                icon = MemoryMixerIconType(grid[i][j]);
                amount = -1;
            } else if (phase == 1) {
                if (to_host) {
                    icon = MemoryMixerIconType(target_card);
                    amount = -1;
                } else {
                    icon = MemoryMixerIconType::MemoryMixerIconType_EMPTY;
                }
            }

            bool high_light = false;
            if (highlight_correct && grid[i][j] == target_card) {
                high_light = true;
            }

            auto grid_cell = CreateMemoryMixerGridCell(builder, icon, amount, high_light);
            grid_cell_buffer.push_back(grid_cell);
        }

        auto row_vector = builder.CreateVector(grid_cell_buffer);
        auto grid_row = CreateMemoryMixerGridRow(builder, row_vector);
        grid_row_buffer.push_back(grid_row);
    }

    auto grid_row_vector = builder.CreateVector(grid_row_buffer);

    std::vector<flatbuffers::Offset<flatbuffers::String>> submitted_names_buffer;
    for (auto& [_, player] : players) {
        if (player.hasSubmitted()) {
            submitted_names_buffer.push_back(builder.CreateString(player.client->name));
        }
    }
    auto submitted_names = builder.CreateVector(submitted_names_buffer);
    
    auto payload = CreateMemoryMixerGridPayload(builder, remaining_time, max_on_card, phase, round, active_players, submitted_names, grid_row_vector);

    auto miniGame = builder.CreateString(get_camel_case_name());

    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_MemoryMixerGrid,
                                                    GameStatePayload_MemoryMixerGridPayload, payload.Union());

    return gameStatePayload;
}

void MemoryMixer_MiniGame::send_player_submitted(int client_id, bool submitted) {
    flatbuffers::FlatBufferBuilder builder;

    auto it = players.find(client_id);
    if (it == players.end()) {
        return;
    }
    auto& player = it->second;
    auto payload = CreateMemoryMixerPlayerSubmittedPayload(builder, submitted, player.submitted_x, player.submitted_y);

    auto miniGame = builder.CreateString(get_camel_case_name());

    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_MemoryMixerPlayerSubmitted,
                                                      GameStatePayload_MemoryMixerPlayerSubmittedPayload, payload.Union());

    // Send payload to client
    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void MemoryMixer_MiniGame::send_results(int client_id) {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<std::pair<Client *, int>> clientRanking = getMinigameResult();

    std::vector<flatbuffers::Offset<FBMemoryMixerResultPair>> result_pair_buffer;
    for (int i = 0; i < clientRanking.size(); i++) {
        auto it = players.find(clientRanking[i].first->client_id);
        if (it == players.end()) {
            continue;
        }
        auto& player = it->second;

        auto result_pair = CreateFBMemoryMixerResultPair(builder, clientRanking[i].second, builder.CreateString(clientRanking[i].first->name), player.finished_round);

        result_pair_buffer.push_back(result_pair);
    }
    auto result_pair = builder.CreateVector(result_pair_buffer);

    auto payload = CreateMemoryMixerResultPayload(builder, round, result_pair);

    auto miniGame = builder.CreateString(get_camel_case_name());

    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_MemoryMixerResult,
                                                      GameStatePayload_MemoryMixerResultPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());

}

void MemoryMixer_MiniGame::process_input(const MiniGamePayloadType* payload, Client* from) {
    if (mini_game_phase != 1) {
        return;
    }

    switch(payload->gamestatetype()) {
        case GameStateType_MemoryMixerPlayerInput: {
            auto input = payload->gamestatepayload_as_MemoryMixerPlayerInputPayload();
            if (input == nullptr) {
                return;
            }

            if (input->x() < 0 || input->x() >= grid_size || input->y() < 0 || input->y() >= grid_size) {
                return;
            }

            int amount = 0;
            for (auto& [_, player] : players) {
                if (player.eliminated) {
                    continue;
                }
                if (player.submitted_x == input->x() && player.submitted_y == input->y()) {
                    amount++;
                }
            }
            if (amount > max_on_card) {
                return;
            }

            // Only players that were there at the start play. Never insert: an entry made here
            // would be a player without a client.
            auto it = players.find(from->client_id);
            if (it == players.end()) {
                return;
            }
            MemoryMixer_Player& player = it->second;
            player.submit(input->x(), input->y(), game->clock_ms());
            send_player_submitted(from->client_id, true);
        }
    }
}

void MemoryMixer_MiniGame::clients_changed(int client_id, bool joined) {
    if (!joined && players.find(client_id) != players.end()) {
        players.erase(client_id);
    }
}

std::vector<std::pair<Client *, int>> MemoryMixer_MiniGame::getMinigameResult() {
    std::vector<MemoryMixer_Player> sorted_players;
    for (auto& [_, player] : players) {
        sorted_players.push_back(player);
    }

    // Placements tie on finished_round alone; within one, the earliest submission is listed first
    std::stable_sort(sorted_players.begin(), sorted_players.end(), [](const MemoryMixer_Player& a, const MemoryMixer_Player& b) {
        return a.submitted_time < b.submitted_time;
    });
    return rank_by(sorted_players,
                   [](const MemoryMixer_Player& player) { return player.client; },
                   [](const MemoryMixer_Player& a, const MemoryMixer_Player& b) { return a.finished_round > b.finished_round; });
}
