#include <doctest/doctest.h>

#include <chrono>
#include <functional>
#include <vector>

#include "../src/util/game_loop.h"

// Drives GameLoop::run_due by hand. t0 is taken *before* a timer is added, so the timer is due at
// t0 + delay + (a few µs): "not yet" at t0 + delay - 1ms and "fired" at t0 + delay + 50ms are
// both deterministic without a fake clock. Game's ticker is the registry's only user in the
// server (tests/game-flow-test.cpp covers it); these cases pin the registry itself.

using Clock = GameLoop::Clock;
using std::chrono::milliseconds;

TEST_CASE("GameLoop: a one-shot fires once, not early, and unregisters itself") {
    int fired = 0;
    auto t0 = Clock::now();
    GameLoop::add([&] { fired++; }, 100, 0);
    CHECK_EQ(GameLoop::timer_count(), 1);

    GameLoop::run_due(t0 + milliseconds(99));
    CHECK_EQ(fired, 0);
    GameLoop::run_due(t0 + milliseconds(150));
    CHECK_EQ(fired, 1);
    GameLoop::run_due(t0 + milliseconds(1000));
    CHECK_EQ(fired, 1);
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("GameLoop: an interval repeats, with catch-up capped per wake") {
    int fired = 0;
    auto t0 = Clock::now();
    LoopTimerId id = GameLoop::add([&] { fired++; }, 100, 100);

    GameLoop::run_due(t0 + milliseconds(150));
    CHECK_EQ(fired, 1);
    GameLoop::run_due(t0 + milliseconds(250));
    CHECK_EQ(fired, 2);

    // 10 intervals late: only MAX_CATCHUP_FIRINGS fire, the rest of the backlog is dropped
    GameLoop::run_due(t0 + milliseconds(1250));
    CHECK_EQ(fired, 2 + MAX_CATCHUP_FIRINGS);
    GameLoop::run_due(t0 + milliseconds(1251));
    CHECK_EQ(fired, 2 + MAX_CATCHUP_FIRINGS);
    // The next one is due an interval after that late wake
    GameLoop::run_due(t0 + milliseconds(1400));
    CHECK_EQ(fired, 3 + MAX_CATCHUP_FIRINGS);
    CHECK_EQ(GameLoop::timer_count(), 1);

    GameLoop::remove(id);
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("GameLoop: remove then add runs only the new callback (zombie regression)") {
    int old_fired = 0;
    int new_fired = 0;
    auto t0 = Clock::now();
    LoopTimerId old_id = GameLoop::add([&] { old_fired++; }, 100, 100);
    GameLoop::remove(old_id);
    LoopTimerId new_id = GameLoop::add([&] { new_fired++; }, 100, 0);
    CHECK_NE(new_id, old_id);
    CHECK_EQ(GameLoop::timer_count(), 1);

    // Every add gets a fresh id: removing the stale one again leaves the new timer alone
    GameLoop::remove(old_id);
    CHECK_EQ(GameLoop::timer_count(), 1);

    GameLoop::run_due(t0 + milliseconds(150));
    GameLoop::run_due(t0 + milliseconds(1000));
    CHECK_EQ(old_fired, 0);
    CHECK_EQ(new_fired, 1);
    CHECK_EQ(GameLoop::timer_count(), 0);

    // Removing 0 (no timer) or an id that already fired is a no-op
    GameLoop::remove(0);
    GameLoop::remove(new_id);
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("GameLoop: a callback may remove itself, add a timer or remove another one") {
    SUBCASE("an interval removes itself") {
        int fired = 0;
        LoopTimerId id = 0;
        auto t0 = Clock::now();
        id = GameLoop::add([&] { fired++; GameLoop::remove(id); }, 100, 100);
        GameLoop::run_due(t0 + milliseconds(1000));
        GameLoop::run_due(t0 + milliseconds(2000));
        CHECK_EQ(fired, 1);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }

    SUBCASE("a one-shot adds the next one, due relative to the wake it was added in") {
        int fired = 0;
        auto t0 = Clock::now();
        std::function<void()> again = [&] {
            fired++;
            if (fired < 3) GameLoop::add(again, 100, 0);
        };
        GameLoop::add(again, 100, 0);
        GameLoop::run_due(t0 + milliseconds(150));
        CHECK_EQ(fired, 1);
        // Added during the wake at t0 + 150: due 100ms after that wake, not after the real clock
        GameLoop::run_due(t0 + milliseconds(249));
        CHECK_EQ(fired, 1);
        GameLoop::run_due(t0 + milliseconds(250));
        CHECK_EQ(fired, 2);
        GameLoop::run_due(t0 + milliseconds(350));
        CHECK_EQ(fired, 3);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }

    SUBCASE("a callback removes another timer that is due in the same wake") {
        int victim_fired = 0;
        auto t0 = Clock::now();
        LoopTimerId victim = 0;
        // Same due time, killer registered first, so it runs first
        GameLoop::add([&] { GameLoop::remove(victim); }, 100, 0);
        victim = GameLoop::add([&] { victim_fired++; }, 100, 100);

        GameLoop::run_due(t0 + milliseconds(150));
        CHECK_EQ(victim_fired, 0);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }
}

TEST_CASE("GameLoop: idles with no timers registered, runs fast while any is") {
    CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);

    // A 1 s interval (a leaderboard's tick rate) still needs the fast cadence
    LoopTimerId slow = GameLoop::add([] {}, 1 SECONDS, 1 SECONDS);
    CHECK_EQ(GameLoop::resolution(), LOOP_RESOLUTION);
    GameLoop::remove(slow);
    CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);

    // A one-shot that fired leaves the loop idle again
    auto t0 = Clock::now();
    GameLoop::add([] {}, 100, 0);
    CHECK_EQ(GameLoop::resolution(), LOOP_RESOLUTION);
    GameLoop::run_due(t0 + milliseconds(150));
    CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);
}

TEST_CASE("GameLoop: in_timer_callback is set only while a timer callback runs") {
    bool inside = false;
    auto t0 = Clock::now();
    GameLoop::add([&] { inside = GameLoop::in_timer_callback(); }, 10, 0);
    CHECK_FALSE(GameLoop::in_timer_callback());
    GameLoop::run_due(t0 + milliseconds(100));
    CHECK(inside);
    CHECK_FALSE(GameLoop::in_timer_callback());
}
