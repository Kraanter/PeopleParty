//
// Created by itssiem on 5/31/24.
//

#include <algorithm>
#include "business_bailout_minigame.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

// The tick must stay dt (100 ms): the path has one point per dt and on_tick indexes it by time / dt
BusinessBailout_Minigame::BusinessBailout_Minigame(Game *game) : MiniGame(game, 100 MILLISECONDS) {
    result_duration = 10 SECONDS;

    minigame_time = pp::random_int(min_duration, max_duration);
    minigame_time = minigame_time / 1000 * 1000;

    int points = minigame_time / dt;
    double value = 0;
    double upward_bias = 1.15;
    double max_step_up = 20.0;
    double min_step_up = 2.0;
    double max_step_down = 25.0;
    double min_step_down = 3.0;

    int direction = 1; // 1 = up, -1 = down
    int same_direction_steps = 0;

    // ensures it doesnt oscillate too much
    int min_steps_same_direction = 6;
    int max_steps_same_direction = 25;

    same_direction_steps = pp::random_int(min_steps_same_direction, max_steps_same_direction - 1);

    for (int i = 0; i < points; ++i) {
        double step;

        if (direction == 1) {
            step = min_step_up + pp::random_int(0, static_cast<int>(max_step_up - min_step_up) - 1);
            step += upward_bias * (static_cast<double>(i) / points);
        } else {
            step = min_step_down + pp::random_int(0, static_cast<int>(max_step_down - min_step_down) - 1);
            step *= 1.0 + pp::random_int(0, 29) / 100.0; // Add slight randomness to downward steps
        }

        value += step * direction;

        if (value < 0) {
            value = 0;
            direction = 1;
            same_direction_steps = min_steps_same_direction;
        }

        path.push_back(value);

        same_direction_steps--;

        if (same_direction_steps <= 0) {
            // Bias towards upward movement, but allow more frequent dips
            if (direction == -1 || pp::random_int(0, 99) < 60) {
                direction = 1;
            } else {
                direction = -1;
            }

            same_direction_steps = pp::random_int(min_steps_same_direction, max_steps_same_direction - 1);
        }
    }

    path.push_back(0);
    path.push_back(0);
}

void BusinessBailout_Minigame::on_start() {
    // `countdown` stays stopped (the base stops it): its time-left would give the crash point away
    players = MiniGame::players();
    for (auto client : players) {
        player_bail_values[client] = 0;
        player_bail_times[client] = 0;
    }
}

void BusinessBailout_Minigame::send_results() {
    flatbuffers::FlatBufferBuilder builder;
    std::vector<flatbuffers::Offset<FBBusinessBailoutResultPair>> result_pairs;
    for (auto player: getMinigameResult()) {
        auto name = builder.CreateString(player.first->name.c_str());
        result_pairs.push_back(CreateFBBusinessBailoutResultPair(builder, name, player_bail_values[player.first], player_bail_times[player.first]));
    }
    auto result_vector = builder.CreateVector(result_pairs);
    auto payload = CreateBusinessBailoutResultPayload(builder, result_vector);
    send([&](Client *client) {
        return client->isHost ||
               std::find(players.begin(), players.end(), client) != players.end();
    }, builder, payload);
}

void BusinessBailout_Minigame::update_value() {
    value = path[time / dt];
}

void BusinessBailout_Minigame::on_tick(int delta_time) {
    // Sub-step instead of shortening the tick: the 100ms tick keeps running,
    // and every path point is still sent, so the host graph keeps its full detail when sped up.
    int steps = speed_multiplier;
    for (int step = 0; step < steps; step++) {
        if (time >= minigame_time) {
            end_game();
            return;
        }
        time += delta_time;

        update_value();

        send_host_data();
    }

    for (auto player: players) {
        if (player_bail_values[player] == 0) {
            send_player_data(player);
        }
    }
}

void BusinessBailout_Minigame::send_host_data() {
    flatbuffers::FlatBufferBuilder builder;
    std::vector<flatbuffers::Offset<PlayerBailout>> player_bailout_buffer;
    for (auto& [player, bail_value] : player_bail_values) {
        auto name = builder.CreateString(player->name.c_str());
        player_bailout_buffer.push_back(CreatePlayerBailout(builder, name, bail_value, player_bail_times[player]));
    }
    auto player_bailouts = builder.CreateVector(player_bailout_buffer);
    auto payload = CreateBusinessBailoutHostPayload(builder, value, time, player_bailouts, speed_multiplier);

    send([&](Client *client) {
        return client->isHost;
    }, builder, payload);
}

void BusinessBailout_Minigame::send_player_data(Client* player) {
    flatbuffers::FlatBufferBuilder builder;
    auto payload = CreateBusinessBailoutPlayerPayload(builder, value, player_bail_values[player] != 0);
    send([&](Client *client) {
        return client->client_id == player->client_id;
    }, builder, payload);
}

std::vector<std::pair<Client *, int>> BusinessBailout_Minigame::getMinigameResult() {
    // Highest bail value first; equal bail values share a placement
    return rank_by(players, [](Client *player) { return player; }, [&](Client *a, Client *b) {
        return player_bail_values[a] > player_bail_values[b];
    });
}

void BusinessBailout_Minigame::process_input(const MiniGamePayloadType *payload, Client *from) {
    switch(payload->gamestatetype()) {
        case GameStateType_BusinessBailoutPlayerInput: {
            // Only the players from the start, and a player can only bail once
            auto bail = player_bail_values.find(from);
            if (bail == player_bail_values.end() || bail->second != 0) break;

            bail->second = value;
            player_bail_times[from] = time;
            send_player_data(from);

            bool everyone_bailed = !players.empty() && std::all_of(players.begin(), players.end(), [&](Client *player) {
                return player_bail_values[player] != 0;
            });
            if (everyone_bailed) {
                speed_multiplier = all_bailed_speed_multiplier;
            }
            break;
        }
    }
}