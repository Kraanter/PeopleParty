//
// Created by itssiem on 5/14/24.
//

#ifndef PEOPLEPARTY_BACKEND_CRAZYCOUNTING_MINI_GAME_H
#define PEOPLEPARTY_BACKEND_CRAZYCOUNTING_MINI_GAME_H


#include "../../flatbuffer/messageClass_generated.h"
#include "crazycounting_entity.h"
#include "../minigame.h"
#include "crazycounting_player.h"
#include <vector>
#include <map>

class CrazyCounting_MiniGame : public MiniGame {
public:
    CrazyCounting_MiniGame(Game* game);
    ~CrazyCounting_MiniGame();
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override;
    std::string get_display_name() override;
    std::string get_camel_case_name() override;
    std::string get_description() override;
    // Read by the dev scenarios (src/dev/scenarios): keep through Phase 3
    int target_count() const { return entity_count; }
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
private:
    const int distribution_mean = 20;
    const int distribution_variance = 4;
    std::vector<CrazyCounting_Entity*> entities;
    // By client_id: the non-host clients when the game started (hides MiniGame::players())
    std::map<int, CrazyCounting_Player> players;
    int time_since_last_time_update;
    int entity_count;
private:
    void send_entities();
    void send_players_update();
    void send_player_update(CrazyCounting_Player& player);
};

#endif //PEOPLEPARTY_BACKEND_CRAZYCOUNTING_MINI_GAME_H
