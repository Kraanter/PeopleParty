#include "leaderboard.h"

#include <cmath>

#include "../game.h"
#include "../util/flatbuffer/flatbuffer_message_builder.h"

Leaderboard::Leaderboard(Game *game) : GameState(game, 1 SECONDS) {
}

void Leaderboard::start() {
    // The podium after the last round stays up longer than the scores between minigames
    countdown.start(game->party->settings->game_finished ? 120 SECONDS : 10 SECONDS);
    send_leaderboard_information();
}

void Leaderboard::tick(int dt) {
    send_leaderboard_information();

    if (countdown.expired()) {
        finished();
    }
}

void Leaderboard::process_input(const Message *payload, Client *from) {
    switch(payload->type()) {
        case MessageType::MessageType_Leaderboard: {
            auto leaderboardPayload = payload->payload_as_LeaderboardPayloadType();
            switch(leaderboardPayload->leaderboardtype()) {
                case LeaderboardType_LeaderboardHostSkip: {
                    auto input = leaderboardPayload->leaderboardpayload_as_LeaderboardHostSkipPayload();
                    if (input->skip()) {
                        finished();
                    }
                    break;
                }
                case LeaderboardType_LeaderboardPlayerSkip: {
                    auto input = leaderboardPayload->leaderboardpayload_as_LeaderboardPlayerSkipPayload();
                    if (input == nullptr) return;
                    if (from == nullptr) return;
                    if (from->isHost) return; // host can't vote to skip

                    // check if player already voted to skip
                    auto name = input->name()->str();
                    for (const auto& player_name : vote_skipped_players) {
                        if (player_name == name) {
                            return; // player already voted to skip
                        }
                    }
                    vote_skipped_players.push_back(name);

                    // check if enough players voted to skip
                    int num_players = 0;
                    for (Client* client: game->get_clients()) {
                        if (client->isHost) continue;
                        num_players++;
                    }
                    int min_to_skip = std::ceil(num_players / 2.0);

                    if ((int)vote_skipped_players.size() >= min_to_skip) {
                        finished();
                        return;
                    }
                }
            }
            break;
        }
    }
}

void Leaderboard::send_leaderboard_information() {
    flatbuffers::FlatBufferBuilder builder;
    std::vector<flatbuffers::Offset<FBLeaderboardPlayer>> players_buffer;

    for (Client* client: game->get_clients()) {
        if (client->isHost) continue;
        if (client == nullptr) continue;

        auto name = builder.CreateString(client->name.c_str());
        int delta_score = game->leaderboard[client].first - game->previous_leaderboard[client].first;

        int delta_position;
        if (game->previous_leaderboard[client].second == 0 || game->previous_leaderboard[client].second == 1000 
            || game->leaderboard[client].second == 1000) {
            delta_position = 0;
        } else {
            delta_position = game->previous_leaderboard[client].second - game->leaderboard[client].second;
        }

        players_buffer.push_back(CreateFBLeaderboardPlayer(builder, name, game->leaderboard[client].second, game->leaderboard[client].first, delta_score, delta_position));
    }

    auto entities_vector = builder.CreateVector(players_buffer);

    // add vote skipped players
    std::vector<flatbuffers::Offset<flatbuffers::String>> vote_skipped_players_buffer;
    for (const auto& player_name : vote_skipped_players) {
        vote_skipped_players_buffer.push_back(builder.CreateString(player_name));
    }
    auto vote_skipped_players_vector = builder.CreateVector(vote_skipped_players_buffer);

    // Encode payload to binary
    auto payload = CreateLeaderboardInformationPayload(builder, countdown.remaining(), game->party->settings->game_finished, entities_vector, vote_skipped_players_vector);

    auto leaderboardPayload = CreateLeaderboardPayloadType(builder, LeaderboardType_LeaderboardInformation,
                                                      LeaderboardPayload_LeaderboardInformationPayload, payload.Union());

    // Send payload to host
    game->party->send_leaderboard([](Client* client) { return true; }, builder, leaderboardPayload.Union());
}
