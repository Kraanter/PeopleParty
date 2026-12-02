#ifndef PEOPLEPARTY_BACKEND_HIGHWAY_HUSTLE_MAP_H
#define PEOPLEPARTY_BACKEND_HIGHWAY_HUSTLE_MAP_H

#include <map>
#include <vector>
#include <cstdlib>
#include <algorithm>
#include "moving_entity.h"
#include "obstacle_entity.h"
#include "../../client.h"

class Client;

class HighwayHustle_Map {
private:
    int obstacle_auto_increment = 0; // the id of the obstacle
    int map_height;
    int map_width;
    int distance_travelled = 0; // the distance travelled by the map
    float speed = 1.0f; // the speed of the map, ramps slowly up
    int last_obstacle_spawned = 0; // the last time an obstacle was spawned (when above ± 1000 it will spawn 1)
    std::vector<int> y_positions = {15, 100, 190, 280, 365, 455}; // lanes in wich the obstacles can spawn
public:
    std::map<Client*, Moving_Entity*> players;
    std::vector<Obstacle_Entity*> obstacles;
public:
    HighwayHustle_Map() { HighwayHustle_Map(0, 0); };
    HighwayHustle_Map(float x, float y);
    ~HighwayHustle_Map();
    void update(unsigned long delta_time);
    void create_players(std::vector<Client *> players);
    void update_player_velocity(Client* player, float x, float y);
    void update_player_event(Client* player, int event_type); // can be stop (0) or start (1), joystick events
    bool check_players_alive();
    // int, not unsigned: distance_travelled starts negative (the pre-race countdown)
    int getDistanceTravelled() { return distance_travelled; };
private:
    void update_obstacles(unsigned long delta_time);
    void create_obstacle();
};


#endif //PEOPLEPARTY_BACKEND_HIGHWAY_HUSTLE_MAP_H