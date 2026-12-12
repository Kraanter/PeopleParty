#include "highway_hustle_mini_game.h"

#include <algorithm>
#include "../../util/ranking.h"

// 33 ms (~30 fps), as before: the map's speed ramp (speed *= 1.0011f) is per tick
HighwayHustle_MiniGame::HighwayHustle_MiniGame(Game *game) : MiniGame(game, 33 MILLISECONDS) {
    map = new HighwayHustle_Map(750, 480);

    result_duration = 5 SECONDS;
    min_players = 2;
    max_players = 12;
}

HighwayHustle_MiniGame::~HighwayHustle_MiniGame() {
    delete map;
}

void HighwayHustle_MiniGame::on_start() {
    map->create_players(game->get_clients());
}

void HighwayHustle_MiniGame::process_input(const MiniGamePayloadType *payload, Client *from) {
    // decode the payload

    //map->update_player_velocity(from, x, y);
    switch(payload->gamestatetype()) {
        case GameStateType_JoystickData: {
            auto input = payload->gamestatepayload_as_JoystickDataPayload();

            if (input->x_pos() != 0 || input->y_pos() != 0) {
                // invert y axis
                map->update_player_velocity(from, input->x_pos(), -input->y_pos());
            }
            break;
        }
        case GameStateType_JoystickEvent: {
            auto input = payload->gamestatepayload_as_JoystickEventPayload();

            switch (input->event_type())
            {
                case JoystickEventType_Start: {
                    // start moving
                    map->update_player_event(from, 1);
                    break;
                }
                case JoystickEventType_Stop: {
                    // stop moving
                    map->update_player_event(from, 0);
                    break;
                }
                break;
            }
        }
        break;
    }
}

void HighwayHustle_MiniGame::on_tick(int delta_time) {
    map->update(delta_time);
    send_host_update();
    for (auto const& [key, val] : map->players) {
        send_player_update(key, val);
    }

    // check if minigame ended
    if (!map->check_players_alive()) {
        // send 1 more update so the player alive has more points
        map->update(delta_time);
        send_host_update();
        for (auto const& [key, val] : map->players) {
            send_player_update(key, val);
        }

        // give remaining players a final score
        for (auto &player : map->players) {
            if (!player.second->is_dead) {
                player.second->final_score = (map->getDistanceTravelled() / 10) + 1;
            }
        }

        // the last frame stays on screen for a second before the results
        end_game(1 SECONDS);
        return;
    }
}

void HighwayHustle_MiniGame::send_host_update()
{
    // Create the flatbuffer object
    flatbuffers::FlatBufferBuilder builder;
    std::vector<flatbuffers::Offset<FBHighwayHustleEntity>> entities_buffer;
    for (auto const& [key, val] : map->players) {
        auto id = builder.CreateString(key->name);
        entities_buffer.push_back(CreateFBHighwayHustleEntity(builder, id, val->position.x, val->position.y, val->car_type, val->is_dead));
    }
    auto entities_vector = builder.CreateVector(entities_buffer);

    std::vector<flatbuffers::Offset<FBHighwayHustleEntity>> obstacles_buffer;
    for (auto const& obstacle : map->obstacles) {
        auto id = builder.CreateString(obstacle->id);
        obstacles_buffer.push_back(CreateFBHighwayHustleEntity(builder, id, obstacle->position.x, obstacle->position.y, obstacle->car_type, false));
    }
    auto obstacles_vector = builder.CreateVector(obstacles_buffer);

    // Encode payload to binary
    auto payload = CreateHighwayHustleHostPayload(builder, entities_vector, obstacles_vector, map->getDistanceTravelled());

    // Send payload to client
    send([this](Client* client) { return client == host(); }, builder, payload);
}

void HighwayHustle_MiniGame::send_player_update(Client *client, Moving_Entity *entity) {
    flatbuffers::FlatBufferBuilder builder;
    // Encode payload to binary
    // Always send the display score (distance / 10), the same unit as final_score
    int score = entity->is_dead ? entity->final_score : std::max(0, map->getDistanceTravelled() / 10);
    auto payload = CreateHighwayHustlePlayerPayload(builder, score, entity->is_dead, entity->car_type);

    // Send payload to client
    send([client](Client* c) { return c == client; }, builder, payload);
}

void HighwayHustle_MiniGame::send_results()
{
    flatbuffers::FlatBufferBuilder builder;
    auto mini_game_result = getMinigameResult();

    std::vector<flatbuffers::Offset<FBHighwayHustleResultPair>> results_buffer;
    for (auto &player: map->players) {
        // get placement from results
        auto placement = 99;
        for (auto &result : mini_game_result) {
            if (result.first == player.first) {
                placement = result.second;
                break;
            }
        }
        // make result pair
        results_buffer.push_back(CreateFBHighwayHustleResultPair(builder, builder.CreateString(player.first->name), player.second->final_score, placement));
    }
    auto results_vector = builder.CreateVector(results_buffer);

    auto payload = CreateHighwayHustleResultPayload(builder, results_vector);

    send([](Client*) { return true; }, builder, payload);
}

std::vector<std::pair<Client *, int>> HighwayHustle_MiniGame::getMinigameResult() {
    // highest final_score first, equal scores share a placement
    std::vector<std::pair<Client*, Moving_Entity*>> entries(map->players.begin(), map->players.end());
    return rank_by(entries,
                   [](const auto& entry) { return entry.first; },
                   [](const auto& a, const auto& b) { return a.second->final_score > b.second->final_score; });
}