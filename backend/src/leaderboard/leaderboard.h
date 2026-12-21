#ifndef LEADERBOARD_H
#define LEADERBOARD_H

#include "../game_state.h"
#include <map>
#include <vector>

class Game;

// The scores between minigames (10 s), or the podium after the last round (120 s). Ticks once a
// second and sends its countdown each time; the host or a majority of the players can skip it.
class Leaderboard: public GameState {
public:
    Leaderboard(Game *game);
    void start() override;
    void tick(int dt) override;
    void clients_changed(int client_id, bool joined) override { };
    void client_resumed(Client* client) override { send_leaderboard_information(); };
private:
    void send_leaderboard_information();
    void process_input(const Message* payload, Client* from) override;
private:
    std::vector<std::string> vote_skipped_players;
};


#endif  // LEADERBOARD_H