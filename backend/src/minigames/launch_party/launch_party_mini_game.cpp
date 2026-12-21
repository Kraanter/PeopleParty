//
// Created by itssiem on 5/31/24.
//

#include "launch_party_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"

#include <algorithm>

LaunchParty_Minigame::LaunchParty_Minigame(Game *game) : RoundMiniGame(game, 100 MILLISECONDS) {
    max_rounds = 2;
    round_result_duration = 5 SECONDS;
    result_duration = 10 SECONDS;
    // The sub-phases use the countdown; GREEN's expiry ends the round
    end_round_on_timeout = false;
    end_round_when_all_submitted = true;
}

void LaunchParty_Minigame::on_round_start(int round) {
    phase = LaunchParty_Phase::LIGHTS;
    lights_time = 4 SECONDS;
    green_time = 5 SECONDS;
    wait_for_green_time = pp::random_int(1500 MILLISECONDS, 4 SECONDS);
    countdown.start(4 SECONDS);

    for (auto& [id, player] : players) {
        player.reaction = LAUNCH_PARTY_PENDING;
        // Resets the phone's time from the last round
        if (round > 1) send_player_time(player, LAUNCH_PARTY_PENDING);
    }
}

void LaunchParty_Minigame::on_round_tick(int dt) {
    auto everyone = [this](Client* c) { return is_host_or_player(c); };

    if (phase == LaunchParty_Phase::LIGHTS) {
        lights_time -= dt;
        send_lights(everyone);

        if (lights_time <= 0) {
            phase = LaunchParty_Phase::WAIT_FOR_GREEN;
            // the wait for green is random: its length stays secret
            countdown.start_hidden(wait_for_green_time);
            phase_start = game->clock_ms();
            send_lights(everyone);
        }
    } else if (phase == LaunchParty_Phase::WAIT_FOR_GREEN) {
        wait_for_green_time -= dt;
        send_lights(everyone);

        if (wait_for_green_time <= 0) {
            phase = LaunchParty_Phase::GREEN;
            // start the green timer first, so the green-light message carries it
            countdown.start(5 SECONDS);
            send_lights(everyone);
            phase_start = game->clock_ms();
        }
    } else {
        green_time -= dt;
        if (green_time <= 0) end_round();
    }
}

void LaunchParty_Minigame::process_round_input(const MiniGamePayloadType *payload, Client *from) {
    if (payload->gamestatetype() != GameStateType_LaunchPartyPlayerInput) return;
    auto input = payload->gamestatepayload_as_LaunchPartyPlayerInputPayload();
    LaunchParty_Player* player = find_player(from);
    // not playing (the host, or a late joiner), or already pressed this round
    if (input == nullptr || player == nullptr || player->submitted) return;

    // to calculate the network delay: the phone answers the 4th light once, without pressing
    if (phase == LaunchParty_Phase::WAIT_FOR_GREEN && !input->pressed()) {
        player->lag_time = static_cast<int>(game->clock_ms() - phase_start);
    }
    if (!input->pressed()) return;

    if (phase == LaunchParty_Phase::GREEN) {
        player->reaction = static_cast<int>(game->clock_ms() - phase_start) - player->lag_time;
        send_player_time(*player, player->reaction);
    } else {
        // false start: the phone shows how early, the score is 5 s + the wait that was left
        send_player_time(*player, -wait_for_green_time);
        player->reaction = 5 SECONDS + wait_for_green_time;
    }
    submit(*player);
}

void LaunchParty_Minigame::on_round_end(int round) {
    for (auto& [id, player] : players) {
        if (player.reaction == LAUNCH_PARTY_PENDING) player.reaction = 10 SECONDS; // never pressed
        player.times[round - 1] = player.reaction;
        player.total += player.reaction;
    }
}

void LaunchParty_Minigame::client_resumed(Client* client) {
    RoundMiniGame::client_resumed(client);
    // The lights are resent every tick except during green
    if (stage() == MiniGameStage::PLAYING && round_stage == RoundStage::PLAYING) {
        send_lights([client](Client* c) { return c == client; });
    }
}

int LaunchParty_Minigame::lights_on() const {
    switch (phase) {
        case LaunchParty_Phase::LIGHTS: return (4 SECONDS - lights_time) / 1000;
        case LaunchParty_Phase::WAIT_FOR_GREEN: return 4;
        case LaunchParty_Phase::GREEN: return 5;
    }
    return 0;
}

void LaunchParty_Minigame::send_lights(const std::function<bool(Client*)>& filter) {
    flatbuffers::FlatBufferBuilder builder;
    // there is no practice round any more: `pratice` is always false
    auto payload = CreateLaunchPartyLightsPayload(builder, false, lights_on());
    send(filter, builder, payload);
}

void LaunchParty_Minigame::send_player_time(const LaunchParty_Player& player, int time) {
    flatbuffers::FlatBufferBuilder builder;
    auto payload = CreateLaunchPartyPlayerTimePayload(builder, time);
    Client* client = player.client;
    send([client](Client* c) { return c == client; }, builder, payload);
}

// `totals`: the final result (summed totals), otherwise this round's times
void LaunchParty_Minigame::send_result_payload(const std::vector<const LaunchParty_Player*>& ordered, bool totals) {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBLaunchPartyResultPair>> results;
    for (const LaunchParty_Player* player : ordered) {
        std::vector<int64_t> round_times(player->times.begin(), player->times.begin() + current_round);
        auto round_times_vector = builder.CreateVector(round_times);
        auto name = builder.CreateString(player->client->name);
        uint64_t time = totals ? player->total : player->times[current_round - 1];
        results.push_back(CreateFBLaunchPartyResultPair(builder, name, time, round_times_vector));
    }
    auto results_vector = builder.CreateVector(results);

    auto payload = CreateLaunchPartyResultPayload(builder, results_vector, totals);
    send([this](Client* c) { return is_host_or_player(c); }, builder, payload);
}

// This round's times, fastest first
void LaunchParty_Minigame::send_round_result() {
    std::vector<const LaunchParty_Player*> ordered = player_list();
    int round = current_round;
    std::stable_sort(ordered.begin(), ordered.end(), [round](const LaunchParty_Player* a, const LaunchParty_Player* b) {
        return a->times[round - 1] < b->times[round - 1];
    });
    send_result_payload(ordered, false);
}

// The summed totals, in placement order
void LaunchParty_Minigame::send_results() {
    std::vector<const LaunchParty_Player*> ordered;
    for (auto& [client, placement] : getMinigameResult()) {
        if (const LaunchParty_Player* player = find_player(client)) ordered.push_back(player);
    }
    send_result_payload(ordered, true);
}

// The lowest total first; equal totals share a placement
bool LaunchParty_Minigame::ranks_before(const LaunchParty_Player& a, const LaunchParty_Player& b) const {
    return a.total < b.total;
}
