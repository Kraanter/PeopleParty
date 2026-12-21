#ifndef PEOPLEPARTY_BACKEND_HIGHWAY_HUSTLE_MINI_GAME_H
#define PEOPLEPARTY_BACKEND_HIGHWAY_HUSTLE_MINI_GAME_H


#include "../../flatbuffer/messageClass_generated.h"
#include "../minigame.h"
#include "highway_hustle_map.h"
#include <vector>
#include <map>

class HighwayHustle_Map;

class HighwayHustle_MiniGame : public MiniGame {
private:
    HighwayHustle_Map* map;
public:
    HighwayHustle_MiniGame(Game* game);
    ~HighwayHustle_MiniGame();
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override { };
    std::string get_display_name() override { return "Highway Hustle"; };
    std::string get_camel_case_name() override { return "highwayHustle"; };
    std::string get_description() override { return "Manouver through the trafic, watch out for the other cars!"; };
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
private:
    void send_host_update();
    void send_player_update(Client *client, Moving_Entity *entity);
};

#endif //PEOPLEPARTY_BACKEND_HIGHWAY_HUSTLE_MINI_GAME_H
