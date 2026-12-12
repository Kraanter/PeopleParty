//
// Created by itssiem on 5/15/24.
//

#ifndef PEOPLEPARTY_BACKEND_GAME_H
#define PEOPLEPARTY_BACKEND_GAME_H

#include "flatbuffer/messageClass_generated.h"
#include "minigames/minigame.h"
#include "partyprep/partyprep.h"
#include "partyprep/party_settings.h"
#include "leaderboard/leaderboard.h"
#include "party.h"
#include "util/game_loop.h"
#include "minigames/crazy_counting/crazycounting_mini_game.h"
#include "minigames/memory_mixer/memorymixer_mini_game.h"
#include "minigames/business_bailout/business_bailout_minigame.h"
#include "minigames/rps_bracket/rps_bracket_minigame.h"
#include "minigames/launch_party/launch_party_mini_game.h"
#include "minigames/right_on_time/right_on_time_mini_game.h"
#include "minigames/highway_hustle/highway_hustle_mini_game.h"
#include "minigames/marble_mania/marble_mania_mini_game.h"
#include "minigames/unscrambled/unscrambled_mini_game.h"
#include "minigames/teambased_pong/teambased_pong_minigame.h"
#include "minigames/shell_shuffle/shell_shuffle_mini_game.h"
#include <queue>
#include <map>
#include <algorithm>
#include <cstdint>

class PartyPrep;
class Leaderboard;
class MiniGame;
class Party;
class GameState;
class Client;
class ScenarioDirector;
struct Scenario;

// The most fixed ticks one wake may run for a state that fell behind; the rest of the backlog is
// dropped, like GameLoop's catch-up cap for timers
inline constexpr int MAX_CATCHUP_STEPS = 3;

// Runs one party's states: PartyPrep → MiniGame → Leaderboard → … It owns the current state, ticks
// it at its fixed tick_interval, and switches to the next one only at a safe point, never on the
// finished state's own call stack. See docs/backend-infrastructure-plan.md, Phase 2a.
class Game
{
public:
    Game(Party *party);
    ~Game();
    // Installs the first state (PartyPrep). Called once, after party->game is set.
    void start();
    // Advances the current state by `elapsed` ms of game time, in fixed ticks
    void advance(int elapsed);
    // Called by GameState::finished(): decides the next state; it is installed at the next safe point
    void state_finished(GameState* state);
    // Registers or removes this game's tick with GameLoop: it ticks while a state transition is
    // pending, or while the current state ticks and isn't paused
    void refresh_ticker();
    GameState* current_state() const { return current_gamestate; }
    // Game time in ms (steady_clock, through GameLoop::wake_time so tests drive it; a scenario's
    // virtual clock while one is attached). Every clock read in game logic goes through this, never
    // a std::chrono clock directly.
    std::int64_t clock_ms() const;

    // Scenario mode (dev only, Phase 2c): adds the scenario's bots and plays its game with them.
    // Call once, right after start().
    void attach_scenario(const Scenario& scenario);
    ScenarioDirector* scenario() const { return director; }

    int getPartyId();
    // A socket message: delivered, then a finished state is replaced
    void process_input(const Message *payload, Client *from);
    // Delivers a message to the current state (Pause to set_paused) without applying a transition.
    // The scenario director sends bot input through this from inside advance().
    void deliver_input(const Message *payload, Client *from);
    void clients_changed(int client_id, bool joined);
    void client_resumed(Client* client);
    void host_disconnected();
    const std::vector<Client *> get_clients();
    void update_leaderboard(std::vector<std::pair<Client *, int>> minigame_result); // first is client, second is placement
private:
    void add_minigames();
    // The state after PartyPrep or a Leaderboard: the next minigame, a Leaderboard when every
    // queued minigame was skipped, or a fresh PartyPrep once the last round was played
    GameState* next_state();
    void apply_pending_transition();
    void on_wake();
public:
    std::map<const Client*, std::pair<int, int>, ClientIdLess> leaderboard; // first is score, seccond is placement
    std::map<const Client*, std::pair<int, int>, ClientIdLess> previous_leaderboard;
    Party *party;

private:
    GameState *current_gamestate = nullptr;
    // The next state, decided by state_finished and installed at the next safe point
    GameState *pending_state = nullptr;
    std::queue<MiniGame *> miniGames;
    std::string last_minigame;

    ScenarioDirector *director = nullptr;

    int accumulator = 0;   // game time not yet ticked, ms
    LoopTimerId ticker = 0;
    GameLoop::Clock::time_point last_advance;
};

#endif // PEOPLEPARTY_BACKEND_GAME_H