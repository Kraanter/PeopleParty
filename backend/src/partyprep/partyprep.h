#ifndef Party_Prep_H
#define Party_Prep_H

#include "../game_state.h"

class Game;

// The lobby: players join, the host picks the minigames and rounds and starts the game. Not ticked
// (no timer) and not pausable.
class PartyPrep: public GameState {
public:
    PartyPrep(Game *game);
    void start() override;
    void clients_changed(int client_id, bool joined) override;
    void client_resumed(Client* client) override;
    // The lobby isn't pausable: ignore the host's Pause and the automatic pause on a host drop
    void set_paused(bool pause) override {}
    // The host's settings screen (also refreshed by a scenario after it pins the settings)
    void send_host_party_settings();
private:
    // The host's player list plus every client's party info
    void send_lobby_state();
    void send_host_information();
    void send_player_information(int client_id);
    void process_input(const Message* payload, Client* from) override;
};

#endif  // Party_Prep_H