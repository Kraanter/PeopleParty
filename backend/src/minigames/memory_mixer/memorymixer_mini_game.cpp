#include "memorymixer_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

#include <algorithm>
#include <cmath>

MemoryMixer_MiniGame::MemoryMixer_MiniGame(Game* game) : RoundMiniGame(game, 300 MILLISECONDS) {
    result_duration = 5 SECONDS;

    // Rounds until at most one player is left. Each round runs MEMORISE → GUESS (ends early once
    // every active player picked) → one HIGHLIGHT tick, then ends the round itself.
    elimination = true;
    end_round_when_all_submitted = false;
    end_round_on_timeout = false;
    round_result_duration = 5 SECONDS;

    grid_size = 5;
    unique_symbols = 3;
    max_correct = 0;
    max_on_card = 0;
    target_card = CARD_BALLOON;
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

void MemoryMixer_MiniGame::set_round_difficulty(int round, double amount_of_players) {
    // max 100% of players can go to round 2
    // max 75% of players to round 3
    // max 75% of players to round 4
    // max 50% of players to round 5
    // max 25% of players to round 6
    if (round == 1) {
        unique_symbols = 3;
    } else if (round == 2) {
        unique_symbols = 4;
    } else if (round == 3) {
        unique_symbols = 5;
    } else if (round == 4) {
        unique_symbols = 6;
    } else if (round >= 5) {
        unique_symbols = 7;
    }

    max_correct = (grid_size * grid_size) / unique_symbols;

    // 0 from round 4 (25 / 6 / 6): dividing by it gave infinity, and converting that to int is
    // undefined behaviour (UBSan reports it). max_on_card is overridden below anyway.
    int per_symbol = max_correct / unique_symbols;
    if (per_symbol > 0 && amount_of_players > per_symbol) {
        max_on_card = std::ceil(amount_of_players / per_symbol);
        if (max_on_card < 1) {
            max_on_card = 1;
        }
        
    } else {
        max_on_card = 1;
    }

    if ((round == 1 || round == 2) && max_on_card < 2) {
        max_on_card = 2;
    }

    // for now 'remove' the max_on_card (removing this causes the round 4 break bug)
    max_on_card = 99;
}

void MemoryMixer_MiniGame::on_round_start(int round) {
    phase = MemoryMixer_Phase::MEMORISE;
    remaining_time = memorise_time;
    countdown.start(memorise_time);

    set_round_difficulty(round, active_player_count());

    create_grid();
}

void MemoryMixer_MiniGame::on_round_tick(int delta_time) {
    remaining_time -= delta_time;

    // If all the players submitted, end the guess phase
    if (phase == MemoryMixer_Phase::GUESS && all_active_submitted()) {
        remaining_time = 0;
    }

    if (remaining_time <= 0) {
        if (phase == MemoryMixer_Phase::MEMORISE) {
            phase = MemoryMixer_Phase::GUESS;
            remaining_time = guess_time;
            countdown.start(guess_time);
        } else if (phase == MemoryMixer_Phase::GUESS) {
            phase = MemoryMixer_Phase::HIGHLIGHT;
            remaining_time = 0;
            // The answer is shown for one tick, then the round result
            countdown.stop();
        } else {
            end_round();
            return;
        }
    }

    send_grid(phase == MemoryMixer_Phase::HIGHLIGHT);
}

void MemoryMixer_MiniGame::on_round_end(int round) {
    correct_names.clear();
    wrong_names.clear();

    // No pick, or a cell without the symbol, eliminates
    for (auto& [_, player] : players) {
        if (player.eliminated) {
            continue;
        }
        if (player.submitted_x == -1 || player.submitted_y == -1) {
            wrong_names.push_back(player.client->name);
            eliminate(player);
        } else if (grid[player.submitted_x][player.submitted_y] == target_card) {
            correct_names.push_back(player.client->name);
        } else {
            wrong_names.push_back(player.client->name);
            eliminate(player);
        }
    }

    for (auto& [_, player] : players) {
        player.submitted_x = -1;
        player.submitted_y = -1;
    }
}

void MemoryMixer_MiniGame::send_round_result() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<flatbuffers::String>> correct_names_buffer;
    std::vector<flatbuffers::Offset<flatbuffers::String>> wrong_names_buffer;

    for (const std::string& name : correct_names) {
        correct_names_buffer.push_back(builder.CreateString(name));
    }
    for (const std::string& name : wrong_names) {
        wrong_names_buffer.push_back(builder.CreateString(name));
    }

    auto correct_names_vector = builder.CreateVector(correct_names_buffer);
    auto wrong_names_vector = builder.CreateVector(wrong_names_buffer);

    auto payload = CreateMemoryMixerRoundResultPayload(builder, current_round, correct_names_vector, wrong_names_vector);
    send([this](Client* client) { return is_host_or_player(client); }, builder, payload);

    // The picks were cleared for the next round
    for (const auto& [_, player] : players) {
        send_player_submitted(player, false);
    }
}

void MemoryMixer_MiniGame::send_grid(bool highlight_correct) {
    // The host and every player still in the game
    auto active_player = [this](Client* client) {
        const MemoryMixer_Player* player = find_player(client);
        return player != nullptr && !player->eliminated;
    };

    if (phase == MemoryMixer_Phase::GUESS) {
        // The host shows the symbol to find, the players an empty grid to tap
        flatbuffers::FlatBufferBuilder host_builder;
        auto host_payload = build_grid(host_builder, true, highlight_correct);
        send([this](Client* client) { return client == host(); }, host_builder, host_payload);

        flatbuffers::FlatBufferBuilder player_builder;
        auto player_payload = build_grid(player_builder, false, highlight_correct);
        send(active_player, player_builder, player_payload);
    } else {
        flatbuffers::FlatBufferBuilder builder;
        auto payload = build_grid(builder, false, highlight_correct);
        send([this, active_player](Client* client) { return client == host() || active_player(client); }, builder, payload);
    }
}

flatbuffers::Offset<MemoryMixerGridPayload> MemoryMixer_MiniGame::build_grid(flatbuffers::FlatBufferBuilder &builder, bool to_host, bool highlight_correct) {
    int local_grid_size = grid_size;

    if (phase == MemoryMixer_Phase::GUESS) {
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
            if (phase == MemoryMixer_Phase::GUESS) {
                if (to_host) {
                    icon = MemoryMixerIconType(target_card);
                    amount = -1;
                } else {
                    icon = MemoryMixerIconType::MemoryMixerIconType_EMPTY;
                }
            } else {
                icon = MemoryMixerIconType(grid[i][j]);
                amount = -1;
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

    // Who picked a cell this round (the picks are cleared when a round ends)
    std::vector<flatbuffers::Offset<flatbuffers::String>> submitted_names_buffer;
    for (auto& [_, player] : players) {
        if (player.submitted_x != -1 && player.submitted_y != -1) {
            submitted_names_buffer.push_back(builder.CreateString(player.client->name));
        }
    }
    auto submitted_names = builder.CreateVector(submitted_names_buffer);

    return CreateMemoryMixerGridPayload(builder, remaining_time, max_on_card, static_cast<int16_t>(phase), current_round,
                                        active_player_count(), submitted_names, grid_row_vector);
}

void MemoryMixer_MiniGame::send_player_submitted(const MemoryMixer_Player& player, bool submitted) {
    flatbuffers::FlatBufferBuilder builder;

    auto payload = CreateMemoryMixerPlayerSubmittedPayload(builder, submitted, player.submitted_x, player.submitted_y);

    Client* target = player.client;
    send([target](Client* client) { return client == target; }, builder, payload);
}

void MemoryMixer_MiniGame::send_results() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<std::pair<Client *, int>> clientRanking = getMinigameResult();

    std::vector<flatbuffers::Offset<FBMemoryMixerResultPair>> result_pair_buffer;
    for (const auto& [client, placement] : clientRanking) {
        const MemoryMixer_Player* player = find_player(client);
        if (player == nullptr) {
            continue;
        }

        auto name = builder.CreateString(client->name);
        result_pair_buffer.push_back(CreateFBMemoryMixerResultPair(builder, placement, name, finished_round(*player)));
    }
    auto result_pair = builder.CreateVector(result_pair_buffer);

    auto payload = CreateMemoryMixerResultPayload(builder, current_round, result_pair);
    send([this](Client* client) { return is_host_or_player(client); }, builder, payload);
}

void MemoryMixer_MiniGame::process_round_input(const MiniGamePayloadType* payload, Client* from) {
    if (phase != MemoryMixer_Phase::GUESS) {
        return;
    }
    if (payload->gamestatetype() != GameStateType_MemoryMixerPlayerInput) {
        return;
    }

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

    // Only players still in the game pick (a late joiner or an eliminated player is ignored)
    MemoryMixer_Player* player = find_player(from);
    if (player == nullptr || player->eliminated) {
        return;
    }
    // A re-tap overwrites the pick
    player->submitted_x = input->x();
    player->submitted_y = input->y();
    player->submitted_time = game->clock_ms();
    submit(*player);
    send_player_submitted(*player, true);
}

int MemoryMixer_MiniGame::finished_round(const MemoryMixer_Player& player) const {
    // Eliminated in round N: N - 1 was the last one right. A survivor got every round right.
    return player.eliminated ? player.eliminated_in_round - 1 : current_round;
}

bool MemoryMixer_MiniGame::ranks_before(const MemoryMixer_Player& a, const MemoryMixer_Player& b) const {
    return finished_round(a) > finished_round(b);
}

std::vector<std::pair<Client *, int>> MemoryMixer_MiniGame::getMinigameResult() {
    std::vector<const MemoryMixer_Player*> sorted_players = player_list();

    // Placements tie on finished_round alone; within one, the earliest submission is listed first
    std::stable_sort(sorted_players.begin(), sorted_players.end(), [](const MemoryMixer_Player* a, const MemoryMixer_Player* b) {
        return a->submitted_time < b->submitted_time;
    });
    return rank_by(sorted_players,
                   [](const MemoryMixer_Player* player) { return player->client; },
                   [this](const MemoryMixer_Player* a, const MemoryMixer_Player* b) { return ranks_before(*a, *b); });
}
