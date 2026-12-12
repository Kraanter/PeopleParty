#ifndef PEOPLEPARTY_BACKEND_UNSCRAMBLED_MINIGAME_H
#define PEOPLEPARTY_BACKEND_UNSCRAMBLED_MINIGAME_H

#include <map>
#include <math.h>
#include "../minigame.h"
#include "../../util/client_order.h"
#include "word_combinations.h"

class Unscrampled_player_data {
public:
    int score = 0;
    bool has_submitted = false;
    int guess = -1;
    int time_taken = 0;
    int temp_time_taken = 0; // used for round results only
};

class Unscrambled_MiniGame : public MiniGame {
private:
    int max_rounds = 4;
    int round_time = 20 SECONDS;
    std::map<Client*, Unscrampled_player_data, ClientIdLess> players;
    int current_round = 1;
    int current_phase = 0; // 0 = play minigame, 1 = round result
    int time = 0; // time in ms
    // game data
    std::vector<std::vector<std::string>> combinations;
    std::vector<int> round_target;
    std::string current_word;
    std::string current_scrambled_word;
public:
    Unscrambled_MiniGame(Game *game);
    ~Unscrambled_MiniGame();
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override { }
    std::string get_display_name() override { return "Unscrambled"; };
    std::string get_camel_case_name() override { return "unscrambled"; };
    std::string get_description() override { return "Unscramble the words before the time runs out!"; };
    int round_number() const override { return current_round; }
    // Read by the dev scenarios (src/dev/scenarios): keep through Phase 3
    // The current round's correct guess (an index into the round's words); -1 after the last round
    int correct_guess() const {
        return current_round >= 1 && current_round <= (int)round_target.size() ? round_target[current_round - 1] : -1;
    }
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
private:
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
    void send_host_payload_data(int client_id);
    void send_player_payload_data(Client* client);
    void send_round_result_data(int client_id);
    void send_result_data(int client_id);
    void select_random_word();
    void unscramble_word_step();
};


#endif //PEOPLEPARTY_BACKEND_UNSCRAMBLED_MINIGAME_H
