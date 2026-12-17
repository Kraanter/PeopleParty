//
// Created by itssiem on 6/7/24.
//

#ifndef PEOPLEPARTY_BACKEND_RPS_BRACKET_MINIGAME_H
#define PEOPLEPARTY_BACKEND_RPS_BRACKET_MINIGAME_H

#include "../minigame.h"
#include <stack>

enum RPS_Choice {
    NONE = 0,
    ROCK = 1,
    PAPER = 2,
    SCISSORS = 3,
};

struct RPS_Match {
    Client* player1;
    Client* player2;
    RPS_Choice player1_choice;
    RPS_Choice player2_choice;
    Client* winner;
    int remaining_time;
    bool sended_result = false;
};

class RPSBracket_MiniGame : public MiniGame {
public:
    RPSBracket_MiniGame(Game *game);
    // Pops the bracket stack: Game calls it once, nothing else may
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    std::string get_display_name() override { return "Rock Paper Scissors Bracket"; }
    std::string get_camel_case_name() override { return "rpsBracket"; }
    std::string get_description() override { return "Beat All Opponents In A Bracket Style Tournament"; }
    void clients_changed(int client_id, bool joined) override { };

    // For the dev scenarios' bots (src/dev/scenarios): the opponent in `player`'s undecided match
    // once both players are seated, otherwise nullptr
    const Client* current_opponent(const Client* player) const;
protected:
    void on_start() override;
    void on_tick(int delta_time) override;
    void send_results() override;
    void process_input(const MiniGamePayloadType* payload, Client* from) override;
private:
    void send_host_update();
    void send_players_update();
    void create_matches(std::vector<Client*> players);
    void update_matches(int delta_time);
    void evaluate_match(RPS_Match* match);
    void promote_winners();
    void send_match_update(const RPS_Match match);
private:
    // The non-host clients when the game started (hides MiniGame::players())
    std::vector<Client*> players;
    const int match_time = 12 SECONDS;
    std::vector<RPS_Match> matches;
    std::stack<Client*> minigame_result;
};

#endif //PEOPLEPARTY_BACKEND_RPS_BRACKET_MINIGAME_H
