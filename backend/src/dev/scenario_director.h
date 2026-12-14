#ifndef PEOPLEPARTY_BACKEND_SCENARIO_DIRECTOR_H
#define PEOPLEPARTY_BACKEND_SCENARIO_DIRECTOR_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "scenario.h"

class Game;
class GameState;
class Client;

// Plays a Scenario in one party. Owned by Game while scenario mode is on (Game::attach_scenario).
// It adds the bots, keeps the party on the scenario's game for 1 round, reseeds pp::rng right
// before the minigame is constructed (in Game::next_state), and before every tick sends the bot
// inputs that fell due, through the same Game input path a socket uses. In scenario mode Game::clock_ms() is this
// director's virtual clock: it moves only with ticks, so pauses and wall-clock jitter never change
// the outcome, and a bot input reads exactly its scheduled time.
class ScenarioDirector {
public:
    // Pins the settings and creates the bots. The party's game must be started (PartyPrep current).
    ScenarioDirector(Game* game, const Scenario& scenario);

    const Scenario& scenario() const { return scenario_; }
    std::int64_t clock_ms() const { return clock; }

    // Game hooks
    // Game::add_minigames, before it reads the settings: pins them to the scenario's game
    void on_queue_fill();
    // Game::next_state, right before the minigame is constructed: reseeds, and starts a fresh play
    void before_minigame();
    // Before one fixed tick of `dt` ms: sends the inputs due in (now, now + dt], then moves the clock
    void before_tick(GameState* state, int dt);
    // After that tick (the state may have finished, but isn't deleted yet): records the anchors
    void after_tick(GameState* state);
    // Game::state_finished, with the minigame's placements
    void on_result(const std::vector<std::pair<Client*, int>>& placements);
    // Party::send_gamestate, for every recipient of a minigame frame
    void on_sent(const Client* to, const std::string& message);

    // The last play, for the headless runner
    bool has_result() const { return result_ready; }
    const std::vector<std::pair<std::string, int>>& placements() const { return placements_; }
    // Inputs that fell due outside PLAYING, or were never sent
    const std::vector<std::string>& problems() const { return problems_; }
    // FNV-1a over every minigame frame sent (recipient + bytes) during the play
    std::uint64_t frame_digest() const { return digest; }
    // One line per input sent: bot, anchor, due time, stage
    const std::vector<std::string>& trace() const { return trace_; }

private:
    void pin_settings();
    std::string describe(int input) const;

    Game* game;
    const Scenario scenario_;
    std::vector<Client*> bots;

    std::int64_t now = 0;    // virtual time: the end of the last tick
    std::int64_t clock = 0;  // what clock_ms() reports (an input's due time while it is sent)

    // Per play (reset by before_minigame)
    bool playing = false;                    // between before_minigame and on_result
    std::map<int, std::int64_t> anchors;     // 0 = PLAYING start, N = round N's start
    std::vector<bool> sent;
    std::vector<std::pair<std::string, int>> placements_;
    std::vector<std::string> problems_;
    std::vector<std::string> trace_;
    std::uint64_t digest = 0;
    bool result_ready = false;
};

#endif //PEOPLEPARTY_BACKEND_SCENARIO_DIRECTOR_H
