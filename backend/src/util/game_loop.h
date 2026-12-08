#ifndef PEOPLEPARTY_BACKEND_GAME_LOOP_H
#define PEOPLEPARTY_BACKEND_GAME_LOOP_H

#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>

#include "defines.h"

// All game logic runs on the uWS event-loop thread: socket callbacks, and every timer through
// this one uSockets timer. Nothing else may touch parties, clients or game states, so never spawn
// a thread. See docs/backend-infrastructure-plan.md, Phase 1.

using LoopTimerId = std::uint64_t;  // 0 = none

// How often the loop wakes while any ThreadTimer is registered (a minigame or leaderboard runs)
inline constexpr int LOOP_RESOLUTION = 5 MILLISECONDS;
// How often it wakes with no ThreadTimer registered (idle server, lobbies): only the built-in
// tasks need it then. Registering a timer switches back to LOOP_RESOLUTION at once, so a timer is
// never late because the loop was idling. Socket input never waits for a wake.
inline constexpr int IDLE_RESOLUTION = 1 SECONDS;
// A wake taking longer than this is logged: it delays every party on the server
inline constexpr int SLOW_WAKE_WARNING = 10 MILLISECONDS;
// An interval that fell behind fires at most this often per wake; the rest of the backlog is dropped
inline constexpr int MAX_CATCHUP_FIRINGS = 3;

class GameLoop {
public:
    using Clock = std::chrono::steady_clock;

    // Once, on the thread that runs the uWS loop, before run(). Creates the one uSockets timer;
    // it is never closed (closing a timer during dispatch is a use-after-free on kqueue).
    static void start();
    // A built-in periodic task (heartbeat, sweep). Unlike a ThreadTimer callback it may end parties.
    static void every(int interval_ms, void (*task)());

    // Timer registry behind ThreadTimer. repeat_ms 0 = one-shot. Every add gets a fresh id.
    static LoopTimerId add(std::function<void()> callback, int delay_ms, int repeat_ms);
    static void remove(LoopTimerId id);
    // Milliseconds until the timer is due (>= 0); 0 for an unknown id
    static int remaining(LoopTimerId id);

    // Runs every timer and task due at `now`. One wake of the loop; public so tests can drive it.
    static void run_due(Clock::time_point now);

    // Registered ThreadTimer entries (built-in tasks not counted)
    static std::size_t timer_count();
    // The wake interval the loop should run at now: LOOP_RESOLUTION or IDLE_RESOLUTION
    static int resolution();
    // True while a ThreadTimer callback runs: a party must never be ended from there
    static bool in_timer_callback();
    // True on the loop thread, and also before start() (WebSocket constructor, Tests)
    static bool on_loop_thread();
};

inline void assert_loop_thread() { assert(GameLoop::on_loop_thread()); }

#endif //PEOPLEPARTY_BACKEND_GAME_LOOP_H
