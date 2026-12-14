#ifndef PEOPLEPARTY_BACKEND_UNSCRAMBLED_MINIGAME_H
#define PEOPLEPARTY_BACKEND_UNSCRAMBLED_MINIGAME_H

#include <string>
#include <vector>
#include "../round_minigame.h"
#include "word_combinations.h"

struct Unscrambled_Player : RoundPlayer {
    using RoundPlayer::RoundPlayer;
    int score = 0;            // correct guesses
    int guess = -1;           // this round's guess (an index into the round's words), -1 = none
    int time_taken = 0;       // ms over all rounds; a round without a guess counts the whole round
    int round_time_taken = 0; // ms this round, for the round result
};

// 4 rounds of 20 s: pick the unscrambled word from 5 options. One letter is put in place every 2 s.
class Unscrambled_MiniGame : public RoundMiniGame<Unscrambled_Player> {
private:
    int round_time = 20 SECONDS;
    int elapsed = 0; // ms into the current round
    // game data
    std::vector<std::vector<std::string>> combinations;
    std::vector<int> round_target;
    std::string current_word;
    std::string current_scrambled_word;
public:
    Unscrambled_MiniGame(Game *game);
    std::string get_display_name() override { return "Unscrambled"; };
    std::string get_camel_case_name() override { return "unscrambled"; };
    std::string get_description() override { return "Unscramble the words before the time runs out!"; };
    // Read by the dev scenarios (src/dev/scenarios)
    // The current round's correct guess (an index into the round's words); -1 outside the rounds
    int correct_guess() const {
        return current_round >= 1 && current_round <= (int)round_target.size() ? round_target[current_round - 1] : -1;
    }
protected:
    void on_round_start(int round) override;
    void on_round_tick(int dt) override;
    void process_round_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_round_end(int round) override;
    void send_round_result() override;
    void send_results() override;
    bool ranks_before(const Unscrambled_Player& a, const Unscrambled_Player& b) const override;
private:
    void send_host_payload_data();
    void send_player_payload_data(const Unscrambled_Player& player);
    void select_random_word();
    void unscramble_word_step();
};


#endif //PEOPLEPARTY_BACKEND_UNSCRAMBLED_MINIGAME_H
