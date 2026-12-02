//
// Created by itssiem on 5/15/24.
//

#ifndef PEOPLEPARTY_BACKEND_GAME_STATE_H
#define PEOPLEPARTY_BACKEND_GAME_STATE_H


#include "flatbuffer/messageClass_generated.h"

class Game;
class Client;

class GameState {
public:
    GameState(Game* game);
    virtual ~GameState() = default;
    virtual void process_input(const Message* payload, Client* from) = 0;
    virtual void update(int delta_time) = 0;
    int update_interval;
    virtual void clients_changed(int client_id, bool joined) = 0;
    // A detached client re-attached a socket (reconnect / page reload). Resend whatever that
    // client needs to render the current state. Optional: the default does nothing.
    virtual void client_resumed(Client* client) {}
    // Pause or resume this state and broadcast it. Default: not pausable (PartyPrep).
    virtual void set_paused(bool pause) {}
    bool paused = false;
protected:
    virtual void finished() = 0;
    Game* game;
};


#endif //PEOPLEPARTY_BACKEND_GAME_STATE_H
