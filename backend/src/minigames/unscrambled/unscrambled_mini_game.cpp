#include "unscrambled_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

// 100 ms: the unscramble step `time % (2 SECONDS) == 0` needs `time` to land on every multiple of 2 s
Unscrambled_MiniGame::Unscrambled_MiniGame(Game *game) : MiniGame(game, 100 MILLISECONDS) {
    result_duration = 5 SECONDS;

    combinations = Word_Combinations::get_random_word_combinations(max_rounds);

    // loop 0-max_rounds to set a random round_target for each round
    for (int i = 0; i < max_rounds; i++) {
        int target = pp::random_int(0, 4); // random number between 0 and 4
        round_target.push_back(target);
    }
}

Unscrambled_MiniGame::~Unscrambled_MiniGame() {
    players.clear();
    combinations.clear();
    round_target.clear();
}

void Unscrambled_MiniGame::select_random_word() {
    if (current_round - 1 >= combinations.size()) {
        return; // out of bounds
    }
    // select the set with index of current_round - 1
    auto &word_set = combinations[current_round - 1];

    // word is the round_target of current round
    int word_index = round_target[current_round - 1];
    current_word = word_set[word_index];

    // scramble the word
    while (true) {
        // loop until 70% different
        std::string test_scramble = current_word;
        pp::shuffle(test_scramble.begin(), test_scramble.end());
        int diff_count = 0;
        for (size_t i = 0; i < current_word.size(); i++) {
            if (current_word[i] != test_scramble[i]) {
                diff_count++;
            }
        }
        if (diff_count >= current_word.size() * 0.7) {
            current_scrambled_word = test_scramble;
            break;
        }
    }
}

void Unscrambled_MiniGame::unscramble_word_step() {
    // if allready unscrambled, return
    if (current_word == current_scrambled_word) {
        return;
    }

    // set 1 character to the correct position evey function call
    for (size_t i = 0; i < current_word.size(); i++) {
        if (current_word[i] != current_scrambled_word[i]) {
            // find the character in the scrambled word that should be at position i
            char target_char = current_word[i];
            size_t target_index = current_scrambled_word.find(target_char, i);
            if (target_index != std::string::npos) {
                // swap the characters
                std::swap(current_scrambled_word[i], current_scrambled_word[target_index]);
            }
            break; // only one character per step
        }
    }
}

void Unscrambled_MiniGame::on_start() {
    time = round_time;
    current_round = 1;
    current_phase = 0;
    countdown.start(round_time);

    // add players to the game
    for (auto client : game->party->get_clients()) {
        if (!client->isHost) {
            players[client].score = 0;
            players[client].has_submitted = false;
            players[client].guess = -1;
            players[client].time_taken = 0;
            players[client].temp_time_taken = 0;
        }
    }

    select_random_word();
}

void Unscrambled_MiniGame::on_tick(int delta_time) {
    time -= delta_time;

    // if time is up, go to next round/phase
    if (time <= 0) {
        if (current_phase == 0 && current_round <= max_rounds) {
            // go to round result
            current_phase = 1;
            for (auto &player : players) {
                if (!player.second.has_submitted) {
                    // it has not submitted, time_taken is max
                    player.second.time_taken += round_time;
                    player.second.temp_time_taken = round_time;
                }
            }
            countdown.start(5 SECONDS);
            if (Client* host_client = host()) {
                send_round_result_data(host_client->client_id);
            }
            for (auto &player : players) {
                send_round_result_data(player.first->client_id);
            }
            // set timer for result display
            time = 5 SECONDS;
            return;
        } else {
            // go to next round
            current_round++;
            time = round_time;
            current_phase = 0;
            countdown.start(round_time);
            select_random_word();

            // reset player submission status
            for (auto &player : players) {
                player.second.has_submitted = false;
                player.second.guess = -1;
                player.second.temp_time_taken = 0;
            }
            return;
        }
    }

    // if phase is 1, just return (to wait for timer to finish)
    if (current_phase == 1) {
        return;
    }

    // unscramble phase
    // every 2 seconds, unscramble one letter
    if (time % (2 SECONDS) == 0) {
        unscramble_word_step();
    }

    if (current_round == max_rounds + 1) {
        end_game();
        return;
    }
    else {
        // send minigame data
        if (Client* host_client = host()) {
            send_host_payload_data(host_client->client_id);
        }
        for (auto &player : players) {
            send_player_payload_data(player.first);
        }
    }

    // if all players have submitted, go to next round/phase
    bool all_submitted = true;
    for (const auto &player : players) {
        if (!player.second.has_submitted) {
            all_submitted = false;
            break;
        }
    }
    if (all_submitted) {
        time = 0;
    }
}

void Unscrambled_MiniGame::process_input(const MiniGamePayloadType *payload, Client *from) {
    switch(payload->gamestatetype()) {
        case GameStateType_UnscrambledPlayerInput: {
            auto input_payload = payload->gamestatepayload_as_UnscrambledPlayerInputPayload();
            // Only players that were there at the start play: ignore anyone else
            auto it = players.find(from);
            // Only during a round: round_target has no entry for round max_rounds + 1, and late
            // taps during the round result would score after the answer is shown
            if (input_payload && it != players.end() && current_phase == 0 && current_round <= max_rounds) {
                auto &player_data = it->second;
                if (!player_data.has_submitted) { // only process if not allready submitted
                    // check if the guess is correct
                    if (input_payload->guess() == round_target[current_round - 1]) {
                        // correct
                        player_data.score += 1; // increase score by 1
                    }
                    player_data.has_submitted = true; // mark as submitted
                    player_data.guess = input_payload->guess();
                    player_data.temp_time_taken = round_time - time;
                    player_data.time_taken += round_time - time;
                }
            }
            break;
        }
    }
}

void Unscrambled_MiniGame::send_host_payload_data(int client_id) {
    flatbuffers::FlatBufferBuilder builder;

    auto payload = CreateUnscrambledHostPayload(builder, time, current_round, builder.CreateString(current_scrambled_word));

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_UnscrambledHost,
                                                      GameStatePayload_UnscrambledHostPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void Unscrambled_MiniGame::send_player_payload_data(Client* client) {
    flatbuffers::FlatBufferBuilder builder;

    // create vector of current word set
    std::vector<flatbuffers::Offset<flatbuffers::String>> word_vector;
    for (const auto &word : combinations[current_round - 1]) {
        word_vector.push_back(builder.CreateString(word));
    }
    auto words_vector = builder.CreateVector(word_vector);

    // Never players[...] with a looked-up client: a removed player isn't a party member any more
    auto it = players.find(client);
    if (it == players.end()) return;
    const auto& player = it->second;

    auto payload = CreateUnscrambledPlayerPayload(builder, time, current_round, words_vector, player.has_submitted);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_UnscrambledPlayer,
                                                      GameStatePayload_UnscrambledPlayerPayload, payload.Union());

    game->party->send_gamestate([client](Client* c) { return c == client; }, builder, gameStatePayload.Union());
}

void Unscrambled_MiniGame::send_round_result_data(int client_id) {
    flatbuffers::FlatBufferBuilder builder;

    // create vector of results
    std::vector<flatbuffers::Offset<FBUnscrambledRoundResultPair>> results_vector;
    for (const auto &player : players) {
        auto name = builder.CreateString(player.first->name);
        results_vector.push_back(CreateFBUnscrambledRoundResultPair(builder, name, player.second.score, player.second.guess, player.second.temp_time_taken));
    }
    auto resultsPayload = builder.CreateVector(results_vector);

    auto payload = CreateUnscrambledRoundResultPayload(builder, current_round, round_target[current_round - 1], resultsPayload);

    auto miniGame = builder.CreateString(get_camel_case_name());
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_UnscrambledRoundResult,
                                                      GameStatePayload_UnscrambledRoundResultPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

void Unscrambled_MiniGame::send_results() {
    if (Client* host_client = host()) {
        send_result_data(host_client->client_id);
    }
    for (auto &player : players) {
        send_result_data(player.first->client_id);
    }
}

void Unscrambled_MiniGame::send_result_data(int client_id) {
    flatbuffers::FlatBufferBuilder builder;

    // create vector of minigame results
    std::vector<flatbuffers::Offset<FBUnscrambledResultPair>> results_vector;
    auto minigame_results = getMinigameResult();
    for (const auto &result : minigame_results) {
        auto name = builder.CreateString(result.first->name);
        results_vector.push_back(CreateFBUnscrambledResultPair(builder, name, players[result.first].score, players[result.first].time_taken, result.second));
    }
    auto resultsPayload = builder.CreateVector(results_vector);

    auto payload = CreateUnscrambledResultPayload(builder, resultsPayload);

    auto miniGame = builder.CreateString(get_camel_case_name());
    
    auto gameStatePayload = CreateMiniGamePayloadType(builder, miniGame, GameStateType_UnscrambledResult,
                                                      GameStatePayload_UnscrambledResultPayload, payload.Union());

    game->party->send_gamestate([client_id](Client* client) { return client->client_id == client_id; }, builder, gameStatePayload.Union());
}

std::vector<std::pair<Client *, int>> Unscrambled_MiniGame::getMinigameResult() {
    // Highest score first, then the least time taken; equal on both share a placement
    std::vector<std::pair<Client *, Unscrampled_player_data>> items(players.begin(), players.end());
    return rank_by(items,
                   [](const auto &item) { return item.first; },
                   [](const auto &a, const auto &b) {
                       if (a.second.score != b.second.score) return a.second.score > b.second.score;
                       return a.second.time_taken < b.second.time_taken;
                   });
}