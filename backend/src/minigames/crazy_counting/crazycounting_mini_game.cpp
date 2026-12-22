//
// Created by itssiem on 5/14/24.
//

#include <cmath>
#include "crazycounting_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include "../../util/ranking.h"

CrazyCounting_MiniGame::CrazyCounting_MiniGame(Game* game) : MiniGame(game, 32 MILLISECONDS) {
    result_duration = 5 SECONDS;
    time_since_last_time_update = 0 MILLISECONDS;

    this->entity_count = std::round(pp::random_normal(distribution_mean, distribution_variance));
    if (entity_count < 1) {
        entity_count = 1;
    }
}

CrazyCounting_MiniGame::~CrazyCounting_MiniGame() {
    for (CrazyCounting_Entity* entity: entities) {
        delete entity;
    }
}

std::string CrazyCounting_MiniGame::get_display_name() {
    return "Crazy Counting";
}

std::string CrazyCounting_MiniGame::get_camel_case_name() {
    return "crazyCounting";
}

std::string CrazyCounting_MiniGame::get_description() {
    return "Count the party hats as fast as you can and fill in the number on your phone!";
}

void CrazyCounting_MiniGame::on_start() {
    countdown.start(30 SECONDS);

    std::int64_t now = game->clock_ms();
    for (Client* client : MiniGame::players()) {
        players.emplace(client->client_id, CrazyCounting_Player(client, entity_count, now));
    }

    for (int i = 0; i < entity_count; i++) {
        entities.push_back(new CrazyCounting_Entity());
    }
}

void CrazyCounting_MiniGame::send_results() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBCrazyCountingResultPair>> results_buffer;
    for (auto& [_, player] : players) {
        auto result = CreateFBCrazyCountingResultPair(builder, 
            builder.CreateString(player.client->name), 
            player.get_count());
        
        results_buffer.push_back(result);
    }
    auto results_vector = builder.CreateVector(results_buffer);

    auto payload = CreateCrazyCountingResultPayload(builder, entity_count, results_vector);

    send([](Client*) { return true; }, builder, payload);
}

void CrazyCounting_MiniGame::send_entities() {
    // Create the flatbuffer object
    flatbuffers::FlatBufferBuilder builder;
    std::vector<flatbuffers::Offset<FBCrazyCountingEntity>> entities_buffer;
    for (CrazyCounting_Entity* entity: entities) {
        entities_buffer.push_back(CreateFBCrazyCountingEntity(builder, entity->position.x, entity->position.y));
    }
    auto entities_vector = builder.CreateVector(entities_buffer);

    std::vector<flatbuffers::Offset<flatbuffers::String>> submitted_players;
    for (auto& [_, player] : players) {
        if (player.submitted) {
            submitted_players.push_back(builder.CreateString(player.client->name));
        }
    }
    auto submitted_players_vector = builder.CreateVector(submitted_players);

    // Encode payload to binary
    auto payload = CreateCrazyCountingHostEntitiesPayload(builder, countdown.remaining(), entities_vector, submitted_players_vector);

    // Send payload to client
    send([](Client* client) { return client->party->host == client; }, builder, payload);
}

void CrazyCounting_MiniGame::send_players_update() {
    for (auto& [_, player] : players) {
        send_player_update(player);
    }
}

void CrazyCounting_MiniGame::send_player_update(CrazyCounting_Player& player) {
    flatbuffers::FlatBufferBuilder builder;

    auto payload = CreateCrazyCountingPlayerUpdatePayload(builder, player.get_count(), countdown.remaining(), player.submitted);

    Client* target = player.client;
    send([target](Client* client) { return client == target; }, builder, payload);
}

void CrazyCounting_MiniGame::process_input(const MiniGamePayloadType* payload, Client* from) {
    switch(payload->gamestatetype()) {
        case GameStateType_CrazyCountingPlayerInput: {
            // Only the players from the start count
            auto it = players.find(from->client_id);
            if (it == players.end()) break;
            CrazyCounting_Player* player = &it->second;
            std::int64_t now = game->clock_ms();

            auto input = payload->gamestatepayload_as_CrazyCountingPlayerInputPayload();
            switch (input->input_type())
            {
                case Input_Increase: {
                    player->increment_count(now);
                    send_player_update(*player);
                    break;
                }
                case Input_Decrease: {
                    player->decrement_count(now);
                    send_player_update(*player);
                    break;
                }
                case Input_Submit: {
                    player->submit(now);
                    send_player_update(*player);
                    break;
                }
            }
            break;
        }
    }
}

void CrazyCounting_MiniGame::on_tick(int delta_time) {
    time_since_last_time_update += delta_time;
    
    // If all the players submitted, end the game
    bool all_submitted = true;
    for (auto& [_, player] : players) {
        if (!player.submitted) {
            all_submitted = false;
            break;
        }
    }

    if (all_submitted || countdown.expired()) {
        // The host's "Submitted" list gets the last submitter first (end_game restarts countdown),
        // and the linger keeps that frame on screen before the results replace it
        send_entities();
        end_game(2 SECONDS);
        return;
    }

    if (time_since_last_time_update >= 1000) {
        time_since_last_time_update = 0;
        send_players_update();
    }

    for (CrazyCounting_Entity* entity: entities) {
        entity->update(delta_time);
    }
    send_entities();
}

std::vector<std::pair<Client *, int>> CrazyCounting_MiniGame::getMinigameResult() {
    // sort players by count, submitted and time (CrazyCounting_Player::operator<); equal players
    // share a placement
    std::vector<CrazyCounting_Player> sorted_players;
    for (auto& [_, player] : players) {
        sorted_players.push_back(player);
    }
    return rank_by(sorted_players, [](const CrazyCounting_Player& player) { return player.client; },
                   [](const CrazyCounting_Player& a, const CrazyCounting_Player& b) { return a < b; });
}

void CrazyCounting_MiniGame::clients_changed(int client_id, bool joined) {
    if (!joined && players.find(client_id) != players.end()) {
        players.erase(client_id);
    }
}
