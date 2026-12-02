//
// Created by itssiem on 5/31/24.
//

#ifndef PEOPLEPARTY_BACKEND_BUSINESS_BAILOUT_MINIGAME_H
#define PEOPLEPARTY_BACKEND_BUSINESS_BAILOUT_MINIGAME_H

#include <map>
#include "../minigame.h"

class BusinessBailout_Minigame : public MiniGame {
private:
    int introduction_time = 7 SECONDS;
    int minigame_time = 0;
    int result_time = 10 SECONDS;
    int minigame_start_time;
    ThreadTimer introduction_timer;
    ThreadTimer minigame_timer;
    ThreadTimer result_timer;
    std::vector<Client*> players;
    Client* host = nullptr;
    std::map<Client*, int> player_bail_values;
    std::map<Client*, int> player_bail_times;
    unsigned int time = 0;
    int value = 0;
    const int min_duration = 15 SECONDS;
    const int max_duration = 50 SECONDS;
    const int dt = 100 MILLISECONDS;
    // Once every player has bailed there is nothing left to decide, so the rest of the graph
    // plays out faster: each update() tick advances this many dt steps.
    const int all_bailed_speed_multiplier = 2;
    int speed_multiplier = 1;
    std::vector<double> path;
public:
    BusinessBailout_Minigame(Game *game);
    ~BusinessBailout_Minigame();
    void start_introduction() override;
    void start_minigame() override;
    void start_result() override;
    void pause() override;
    void resume() override;
    void update(int delta_time) override;
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override { }
    std::string get_display_name() override { return "Business Bailout"; };
    std::string get_camel_case_name() override { return "businessBailout"; };
    std::string get_description() override { return "Earn the most money, but don't get too greedy!"; };
private:
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
    void send_host_data();
    void send_player_data(Client* player);
    void introduction_update(int delta_time);
    void update_value();
};


#endif //PEOPLEPARTY_BACKEND_BUSINESS_BAILOUT_MINIGAME_H
