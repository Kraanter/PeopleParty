//
// Created by itssiem on 5/15/24.
//

#ifndef PEOPLEPARTY_BACKEND_GAME_STATE_H
#define PEOPLEPARTY_BACKEND_GAME_STATE_H


#include "flatbuffer/messageClass_generated.h"
#include "util/countdown.h"
#include "util/defines.h"

class Game;
class Client;

// The tick a state gets when it doesn't declare its own
inline constexpr int DEFAULT_TICK_INTERVAL = 100 MILLISECONDS;

// One screen of the party: PartyPrep, a MiniGame or the Leaderboard. Game owns the current state,
// calls start() when it becomes current, ticks it at its fixed tick_interval and deletes it after
// it finished(). See docs/archive/backend-infrastructure-plan.md, Phase 2a.
class GameState {
public:
    // tick_interval is fixed for the state's whole life: > 0 ticks every that many ms, 0 = never
    GameState(Game* game, int tick_interval);
    virtual ~GameState();
    // Constructed and not yet deleted, over all parties (queued minigames included). Lets tests
    // check that finished states are freed: LeakSanitizer doesn't run on Apple silicon.
    static int live_count();

    // The state became current: send its first screen, start its countdown
    virtual void start() {}
    // One fixed step of tick_interval ms. Game ticks `countdown` right before it.
    virtual void tick(int dt) {}

    virtual void process_input(const Message* payload, Client* from) = 0;
    virtual void clients_changed(int client_id, bool joined) = 0;
    // A detached client re-attached a socket (reconnect / page reload). Resend whatever that
    // client needs to render the current state. Optional: the default does nothing.
    virtual void client_resumed(Client* client) {}
    // Pause or resume this state and broadcast it to everyone. A paused state isn't ticked, so its
    // countdown holds. PartyPrep overrides this: the lobby isn't pausable.
    virtual void set_paused(bool pause);

    const int tick_interval;
    bool paused = false;
    // The time-left this state reports in every message it sends (Message.timer)
    Countdown countdown;
protected:
    // Called by set_paused when the pause state changes
    virtual void on_pause_changed(bool paused) {}
    // The state is done. Game switches to the next state at its next safe point, never inside this
    // call, so the caller may keep using `this` until it returns. Repeated calls are ignored.
    void finished();
    Game* game;
};


#endif //PEOPLEPARTY_BACKEND_GAME_STATE_H
