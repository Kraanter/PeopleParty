#ifndef PEOPLEPARTY_BACKEND_MARBLE_MANIA_MINI_GAME_H
#define PEOPLEPARTY_BACKEND_MARBLE_MANIA_MINI_GAME_H


#include "../../flatbuffer/messageClass_generated.h"
#include "../minigame.h"
#include "marble_mania_map.h"
#include <vector>
#include <map>

class MarbleManiaMap;

class MarbleMania_MiniGame : public MiniGame {
private:
    // Game-specific properties
    MarbleManiaMap* map;
    bool placementPhaseComplete;
    bool sended_obstacles = false;
public:
    MarbleMania_MiniGame(Game* game);
    ~MarbleMania_MiniGame();
    void client_resumed(Client* client) override;
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override { };
    std::string get_display_name() override { return "Marble Mania"; };
    std::string get_camel_case_name() override { return "marbleMania"; };
    std::string get_description() override { return "Drop your marble and watch it race to the finish line!"; };
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_pause_changed(bool is_paused) override;
private:
    void send_host_update();
    void send_player_update(Client *client);
};

#endif //PEOPLEPARTY_BACKEND_MARBLE_MANIA_MINI_GAME_H
