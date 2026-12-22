#include "highway_hustle_map.h"
#include "../../util/random.h"

HighwayHustle_Map::HighwayHustle_Map(float x, float y) {
    map_height = y;
    map_width = x;

    distance_travelled = -5000; // start at -5000 to give 5s of time to let the players know who is who.
}

HighwayHustle_Map::~HighwayHustle_Map() {
    for (auto &player : players) {
        delete player.second;
    }
    players.clear();
}

void HighwayHustle_Map::create_players(std::vector<Client *> players) {
    // The registry caps the game at 12 players, but someone can join during the introduction, so
    // there may be more: the 12 car colours repeat, and every 6 players start one column further on
    int idx = 0;
    for (auto &player : players) {
        if (!player->isHost) {
            Moving_Entity* entity = new Moving_Entity();

            entity->car_type = idx % 12;
            entity->set_dimensions(entity->car_type); // set the dimensions of the car

            // Lanes top to bottom, then the next column
            entity->position.x = 10 + 140 * (idx / (int)y_positions.size());
            entity->position.y = y_positions[idx % y_positions.size()];
            this->players.insert(std::pair<Client*, Moving_Entity*>(player, entity));

            idx++;
        }
    }
}

void HighwayHustle_Map::update_player_velocity(Client *player, float x, float y) {
    if (players.find(player) != players.end()) {
        Vector2D velocity = Vector2D(x, y);

        // ramp up player velocity when the score (distance) is increasing
        float clampedInput = std::max(0, std::max(0, std::min(12000, distance_travelled)));
        float factor = 0.5f + (clampedInput / 12000) * (1.1f - 0.5f);
        velocity *= factor;

        players[player]->add_velocity(velocity);
    }
}

void HighwayHustle_Map::update_player_event(Client *player, int event_type) {
    if (players.find(player) != players.end()) {
        if (event_type == 0) { // stop
            players[player]->change_joystick_is_moving(false);
        } else if (event_type == 1) { // start
            players[player]->change_joystick_is_moving(true);
        }
    }
}

void HighwayHustle_Map::update(unsigned long delta_time) {
    // update players
    for (auto &player : players) {
        player.second->update(delta_time);

        if (player.second->position.x < 0 && !player.second->is_dead) {
            player.second->position.x = 0;
        }
        if (player.second->position.x > map_width) {
            player.second->position.x = map_width;
        }
        if (player.second->position.y < 0) {
            player.second->position.y = 0;
        }
        if (player.second->position.y > map_height) {
            player.second->position.y = map_height;
        }
    }

    // if in prepare mode, skip the rest of the update
    if (distance_travelled < 0) {
        distance_travelled += delta_time;
        return;
    }

    // update obstacles
    update_obstacles(delta_time);

    // check collisions between players and obstacles
    for (auto &player : players) {
        if (player.second->is_dead) {
            continue;
        }
        for (auto &obstacle : obstacles) {
            // margin of 5 pixels (overlap allowed)
            if (player.second->check_colision(obstacle, -5)) {
                player.second->is_dead = true;
                player.second->velocity = obstacle->velocity;
                player.second->final_score = distance_travelled / 10;
                break;
            }
        }
    }

    // update distance travelled
    distance_travelled += (speed * (delta_time / 10) / 2);
    speed *= 1.0011f;
}

void HighwayHustle_Map::update_obstacles(unsigned long delta_time) {
    // update obstacles
    for (auto &obstacle : obstacles) {
        obstacle->update(delta_time);
    }

    // create new obstacles
    if (obstacles.size() < 50) {
        if ((float) pp::random_unit() < 0.0050f + (float)(distance_travelled / 90) / (float)4000) {
            create_obstacle();
        }
    }

    last_obstacle_spawned += delta_time;
    if (last_obstacle_spawned > 6000 - (float)(distance_travelled / 10)) {
        create_obstacle();
    }

    // delete obstacle if off screen (left side)
    auto it = obstacles.begin();
    while (it != obstacles.end()) {
        if ((*it)->position.x < -(*it)->width) { 
            delete *it; it = obstacles.erase(it); 
        } else {
            it++;
        }
    }
}

void HighwayHustle_Map::create_obstacle() {
    // give random Y position
    int random_index = pp::random_int(0, (int) y_positions.size() - 1);
    int random_y = y_positions[random_index];

    Vector2D position = Vector2D(map_width + 5, random_y);

    Vector2D velocity = Vector2D(-(std::max(0.02f, 0.01f + 0.01f * (float)distance_travelled / 900.0f)), 0);
    Obstacle_Entity* obstacle = new Obstacle_Entity(position, velocity);

    // if position is coliding with another obstacle on the same lane, spawn on other lane (call again)
    for (auto &otherObstacle : obstacles) {
        if (otherObstacle->position.y == obstacle->position.y && obstacle->check_colision(otherObstacle)) {
            delete obstacle;
            obstacle = nullptr;
            create_obstacle();
            return;
        }
    }

    obstacle->id = std::to_string(obstacle_auto_increment);
    obstacle_auto_increment++;

    last_obstacle_spawned = 0;

    obstacles.push_back(obstacle);
}

bool HighwayHustle_Map::check_players_alive()
{
    int alive_players = 0;
    for (auto &player : players) {
        if (!player.second->is_dead) {
            alive_players++;
        }
    }
    
    if (alive_players <= 1) {
        // if only one player is alive, the game is over
        return false;
    }
    return true;
}