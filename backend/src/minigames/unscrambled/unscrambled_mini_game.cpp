#include "unscrambled_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"

Unscrambled_MiniGame::Unscrambled_MiniGame(Game *game) : RoundMiniGame(game, 100 MILLISECONDS) {
    max_rounds = 4;
    round_result_duration = 5 SECONDS;
    result_duration = 5 SECONDS;

    combinations = Word_Combinations::get_random_word_combinations(max_rounds);

    // a random round_target for each round
    for (int i = 0; i < max_rounds; i++) {
        int target = pp::random_int(0, 4); // random number between 0 and 4
        round_target.push_back(target);
    }
}

void Unscrambled_MiniGame::select_random_word() {
    if (current_round - 1 >= (int)combinations.size()) {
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

void Unscrambled_MiniGame::on_round_start(int round) {
    elapsed = 0;
    countdown.start(round_time);
    select_random_word();

    for (auto &[id, player] : players) {
        player.guess = -1;
        player.round_time_taken = 0;
    }
}

void Unscrambled_MiniGame::on_round_tick(int dt) {
    elapsed += dt;
    // The round ends on this tick (the base checks the countdown next)
    if (countdown.expired()) return;

    // every 2 seconds, unscramble one letter
    if (elapsed % (2 SECONDS) == 0) {
        unscramble_word_step();
    }

    send_host_payload_data();
    for (auto &[id, player] : players) {
        send_player_payload_data(player);
    }
}

void Unscrambled_MiniGame::process_round_input(const MiniGamePayloadType *payload, Client *from) {
    if (payload->gamestatetype() != GameStateType_UnscrambledPlayerInput) return;
    auto input_payload = payload->gamestatepayload_as_UnscrambledPlayerInputPayload();
    // Only players that were there at the start play: ignore anyone else. One guess per round.
    Unscrambled_Player* player = find_player(from);
    if (input_payload == nullptr || player == nullptr || player->submitted) return;

    if (input_payload->guess() == round_target[current_round - 1]) {
        player->score += 1;
    }
    player->guess = input_payload->guess();
    player->round_time_taken = elapsed;
    player->time_taken += elapsed;
    submit(*player);
}

void Unscrambled_MiniGame::on_round_end(int round) {
    for (auto &[id, player] : players) {
        if (!player.submitted) {
            // no guess: the whole round counts
            player.time_taken += round_time;
            player.round_time_taken = round_time;
        }
    }
}

void Unscrambled_MiniGame::send_host_payload_data() {
    flatbuffers::FlatBufferBuilder builder;
    auto payload = CreateUnscrambledHostPayload(builder, countdown.remaining(), current_round,
                                                builder.CreateString(current_scrambled_word));
    send([this](Client* c) { return c == host(); }, builder, payload);
}

void Unscrambled_MiniGame::send_player_payload_data(const Unscrambled_Player& player) {
    flatbuffers::FlatBufferBuilder builder;

    // the current word set
    std::vector<flatbuffers::Offset<flatbuffers::String>> word_vector;
    for (const auto &word : combinations[current_round - 1]) {
        word_vector.push_back(builder.CreateString(word));
    }
    auto words_vector = builder.CreateVector(word_vector);

    auto payload = CreateUnscrambledPlayerPayload(builder, countdown.remaining(), current_round, words_vector, player.submitted);
    Client* client = player.client;
    send([client](Client* c) { return c == client; }, builder, payload);
}

void Unscrambled_MiniGame::send_round_result() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBUnscrambledRoundResultPair>> results_vector;
    for (const auto &[id, player] : players) {
        auto name = builder.CreateString(player.client->name);
        results_vector.push_back(CreateFBUnscrambledRoundResultPair(builder, name, player.submitted, player.guess, player.round_time_taken));
    }
    auto results = builder.CreateVector(results_vector);

    auto payload = CreateUnscrambledRoundResultPayload(builder, current_round, round_target[current_round - 1], results);
    send([this](Client* c) { return is_host_or_player(c); }, builder, payload);
}

void Unscrambled_MiniGame::send_results() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBUnscrambledResultPair>> results_vector;
    for (const auto &[client, placement] : getMinigameResult()) {
        const Unscrambled_Player* player = find_player(client);
        if (player == nullptr) continue;
        auto name = builder.CreateString(client->name);
        results_vector.push_back(CreateFBUnscrambledResultPair(builder, name, player->score, player->time_taken, placement));
    }
    auto results = builder.CreateVector(results_vector);

    auto payload = CreateUnscrambledResultPayload(builder, results);
    send([this](Client* c) { return is_host_or_player(c); }, builder, payload);
}

// Highest score first, then the least time taken; equal on both share a placement
bool Unscrambled_MiniGame::ranks_before(const Unscrambled_Player& a, const Unscrambled_Player& b) const {
    if (a.score != b.score) return a.score > b.score;
    return a.time_taken < b.time_taken;
}
