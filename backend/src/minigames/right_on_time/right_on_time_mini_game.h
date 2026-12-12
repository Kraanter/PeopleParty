#ifndef PEOPLEPARTY_BACKEND_RIGHT_ON_TIME_MINIGAME_H
#define PEOPLEPARTY_BACKEND_RIGHT_ON_TIME_MINIGAME_H

#include <map>
#include <math.h>
#include "../minigame.h"
#include "../../util/client_order.h"

struct RightOnTime_Minigame_Player_Data {
    int round_1_diff;
    int round_2_diff;
    int round_3_diff;
    int total_diff;
    bool round_1_submitted;
    bool round_2_submitted;
    bool round_3_submitted;
};

struct RightOnTime_Minigame_Target {
    int round_1_target;
    int round_1_fadeout;
    int round_2_target;
    int round_2_fadeout;
    int round_3_target;
    int round_3_fadeout;
};

class RightOnTime_Minigame : public MiniGame {
private:
    int result_time = 5 SECONDS;
    std::map<Client*, RightOnTime_Minigame_Player_Data, ClientIdLess> players;
    RightOnTime_Minigame_Target* target;
    int current_round = 1;
    int current_phase = 0; // 0 = play minigame, 1 = round result
    int time = 0; // time in ms
public:
    RightOnTime_Minigame(Game *game);
    ~RightOnTime_Minigame();
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override { }
    std::string get_display_name() override { return "Right On Time"; };
    std::string get_camel_case_name() override { return "rightOnTime"; };
    std::string get_description() override { return "Stop the clock when the time is right, should be easy right?"; };
    int round_number() const override { return current_round; }
    // Read by the dev scenarios (src/dev/scenarios): keep through Phase 3
    // The current round's target time in ms (a submission scores `time - target`); 0 after round 3
    int current_target() const;
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
private:
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
    void send_payload_data(int client_id, int round_target, bool round_fadeout);
    void send_round_result_data(int client_id);
    void send_result_data(int client_id);
    void handle_not_pressed(int round, int round_target);
};


#endif //PEOPLEPARTY_BACKEND_RIGHT_ON_TIME_MINIGAME_H
