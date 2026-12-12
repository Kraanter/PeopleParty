#ifndef PEOPLEPARTY_BACKEND_LAUNCH_PARTY_MINIGAME_H
#define PEOPLEPARTY_BACKEND_LAUNCH_PARTY_MINIGAME_H

#include <cstdint>
#include <map>
#include "../minigame.h"
#include "../../util/client_order.h"

struct LaunchParty_Player_Data {
    int reaction_time;
    int lag_time;
};

class LaunchParty_Minigame : public MiniGame {
private:
    std::map<Client*, LaunchParty_Player_Data, ClientIdLess> players;
    int phase = 0; // 0 = lights slowly go red, 1 = wait for light to turn green, 2 = light is green and wait for players, 3 = practice round result
    int lights_time;
    int wait_for_green_time;
    int wait_time;
    int practice_result_time = 0;
    bool practice_round = true;
    std::int64_t reaction_time = 0; // game->clock_ms() when phase 1 (all lights on) or phase 2 (green) began
public:
    LaunchParty_Minigame(Game *game);
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override { }
    std::string get_display_name() override { return "Launch Party"; };
    std::string get_camel_case_name() override { return "launchParty"; };
    std::string get_description() override { return "Test your reaction time!"; };
    // The practice round is round 1, the scored round 2 (Phase 3c makes these 2 scored rounds)
    int round_number() const override { return practice_round ? 1 : 2; }
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
private:
    void start_round();
    void send_lights(int lights_on);
    void send_lights_data(int client_id, int lights_on);
    void send_player_data(Client* player);
    void send_result_data(int client_id);
};


#endif //PEOPLEPARTY_BACKEND_LAUNCH_PARTY_MINIGAME_H
