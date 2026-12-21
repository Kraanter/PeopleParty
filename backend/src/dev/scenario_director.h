#ifndef PEOPLEPARTY_BACKEND_SCENARIO_DIRECTOR_H
#define PEOPLEPARTY_BACKEND_SCENARIO_DIRECTOR_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "frame_recorder.h"
#include "scenario.h"

class Game;
class GameState;
class Client;

// Plays a Scenario in one party. Owned by Game while scenario mode is on (Game::attach_scenario).
// It adds the bots (with their names browser-encoded, as a real join stores them), keeps the party
// on the scenario's game for 1 round, reseeds pp::rng right
// before the minigame is constructed (in Game::next_state), and before every tick sends the bot
// inputs that fell due, through the same Game input path a socket uses. In scenario mode Game::clock_ms() is this
// director's virtual clock: it moves only with ticks, so pauses and wall-clock jitter never change
// the outcome, and a bot input reads exactly its scheduled time.
class ScenarioDirector {
public:
    // Pins the settings. With `record`, every frame a client receives is kept (FrameRecorder): the
    // headless runner records, the live PP_SCENARIO mode doesn't.
    ScenarioDirector(Game* game, const Scenario& scenario, bool record = false);
    // Resends the host's opening lobby frames and creates the bots. Called by Game::attach_scenario
    // once Game::scenario() returns this director, so the bots' lobby frames reach on_frame.
    void start();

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
    // Party::send_message, for every recipient of any frame (the lobby, the minigame, the
    // leaderboard, pauses); heartbeats excluded
    void on_frame(const Client* to, const std::string& message);

    // The last play, for the headless runner
    bool has_result() const { return result_ready; }
    const std::vector<std::pair<std::string, int>>& placements() const { return placements_; }
    // Inputs that fell due outside PLAYING, or were never sent
    const std::vector<std::string>& problems() const { return problems_; }
    // FNV-1a over every minigame frame sent (recipient + bytes) during the play
    std::uint64_t frame_digest() const { return digest; }
    // One line per input sent: bot, anchor, due time, stage
    const std::vector<std::string>& trace() const { return trace_; }

    // Every frame since start(), when recording; nullptr otherwise
    const FrameRecorder* recorder() const { return recording ? &recorder_ : nullptr; }
    // Writes the recording as a fixture for the frontend visual suite. False when not recording or
    // the file can't be written.
    bool write_fixture(const std::string& path) const;

    // The tick that came closest to its state's tick_interval in CPU time (countdown + tick)
    struct TickTiming {
        double ms = 0;      // CPU time the tick took (this thread's; time spent descheduled doesn't count)
        int interval = 0;   // the state's tick_interval
        std::string screen; // e.g. "MiniGame PLAYING ROUND_RESULT"
    };
    const TickTiming& slowest_tick() const { return slowest_tick_; }

private:
    void pin_settings();
    std::string describe(int input) const;
    // The scenario's (plain) name for a bot, or the stored name for anyone else
    std::string plain_name(const Client* client) const;

    Game* game;
    const Scenario scenario_;
    std::vector<Client*> bots;
    bool recording = false;
    FrameRecorder recorder_;

    double tick_started_ms = 0;
    TickTiming slowest_tick_;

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
    // When recording: [virtual ms, round] of every input sent, by the bot's client_id (the fixture's
    // "inputs", for the visual suite's before-input checkpoint)
    std::map<int, std::vector<std::pair<std::int64_t, int>>> input_times_;
};

#endif //PEOPLEPARTY_BACKEND_SCENARIO_DIRECTOR_H
