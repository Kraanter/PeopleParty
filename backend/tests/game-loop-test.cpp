#include <doctest/doctest.h>

#include <chrono>
#include <vector>

#include "../src/util/game_loop.h"
#include "../src/util/thread_timer.h"

// Drives GameLoop::run_due by hand. t0 is taken *before* a timer is set, so the timer is due at
// t0 + delay + (a few µs): "not yet" at t0 + delay - 1ms and "fired" at t0 + delay + 50ms are
// both deterministic without a fake clock.

using Clock = GameLoop::Clock;
using std::chrono::milliseconds;

TEST_CASE("ThreadTimer: a timeout fires once, not early") {
    int fired = 0;
    {
        ThreadTimer timer;
        auto t0 = Clock::now();
        timer.setTimeout([&] { fired++; }, 100);

        GameLoop::run_due(t0 + milliseconds(99));
        CHECK_EQ(fired, 0);
        GameLoop::run_due(t0 + milliseconds(150));
        CHECK_EQ(fired, 1);
        GameLoop::run_due(t0 + milliseconds(1000));
        CHECK_EQ(fired, 1);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("ThreadTimer: an interval repeats, with catch-up capped per wake") {
    int fired = 0;
    {
        ThreadTimer timer;
        auto t0 = Clock::now();
        timer.setInterval([&] { fired++; }, 100);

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
    }
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("ThreadTimer: clear() then set again runs only the new callback (zombie regression)") {
    int old_fired = 0;
    int new_fired = 0;
    {
        ThreadTimer timer;
        auto t0 = Clock::now();
        timer.setInterval([&] { old_fired++; }, 100);
        timer.clear();
        timer.setTimeout([&] { new_fired++; }, 100);
        CHECK_EQ(GameLoop::timer_count(), 1);

        GameLoop::run_due(t0 + milliseconds(150));
        GameLoop::run_due(t0 + milliseconds(1000));
        CHECK_EQ(old_fired, 0);
        CHECK_EQ(new_fired, 1);

        // set* on an armed timer replaces it too
        timer.setInterval([&] { old_fired++; }, 100);
        timer.setTimeout([&] { new_fired++; }, 100);
        CHECK_EQ(GameLoop::timer_count(), 1);
    }
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("ThreadTimer: a callback may clear itself, re-arm itself or destroy another timer") {
    SUBCASE("an interval clears itself") {
        int fired = 0;
        ThreadTimer timer;
        auto t0 = Clock::now();
        timer.setInterval([&] { fired++; timer.clear(); }, 100);
        GameLoop::run_due(t0 + milliseconds(1000));
        GameLoop::run_due(t0 + milliseconds(2000));
        CHECK_EQ(fired, 1);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }

    SUBCASE("a timeout re-arms itself, the next one fires on a later wake") {
        int fired = 0;
        ThreadTimer timer;
        auto t0 = Clock::now();
        std::function<void()> again = [&] {
            fired++;
            if (fired < 3) timer.setTimeout(again, 100);
        };
        timer.setTimeout(again, 100);
        GameLoop::run_due(t0 + milliseconds(150));
        CHECK_EQ(fired, 1);
        // Registered now (later than t0): due at now + 100ms
        auto t1 = Clock::now();
        GameLoop::run_due(t1 + milliseconds(150));
        CHECK_EQ(fired, 2);
        auto t2 = Clock::now();
        GameLoop::run_due(t2 + milliseconds(150));
        CHECK_EQ(fired, 3);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }

    SUBCASE("an interval replaces its own callback while it runs") {
        int first = 0;
        int second = 0;
        ThreadTimer timer;
        auto t0 = Clock::now();
        timer.setInterval([&] {
            first++;
            timer.setInterval([&] { second++; }, 100);
        }, 100);
        GameLoop::run_due(t0 + milliseconds(150));
        CHECK_EQ(first, 1);
        CHECK_EQ(second, 0);
        GameLoop::run_due(Clock::now() + milliseconds(150));
        CHECK_EQ(first, 1);
        CHECK_EQ(second, 1);
        CHECK_EQ(GameLoop::timer_count(), 1);
    }

    SUBCASE("a callback deletes another timer that is due in the same wake") {
        int victim_fired = 0;
        auto* victim = new ThreadTimer();
        ThreadTimer killer;
        auto t0 = Clock::now();
        // Same due time, killer registered first, so it runs first
        killer.setTimeout([&] { delete victim; victim = nullptr; }, 100);
        victim->setInterval([&] { victim_fired++; }, 100);

        GameLoop::run_due(t0 + milliseconds(150));
        CHECK(victim == nullptr);
        CHECK_EQ(victim_fired, 0);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }

    SUBCASE("a callback deletes its own timer") {
        int fired = 0;
        auto* timer = new ThreadTimer();
        auto t0 = Clock::now();
        timer->setInterval([&] { fired++; delete timer; timer = nullptr; }, 100);
        GameLoop::run_due(t0 + milliseconds(1000));
        CHECK_EQ(fired, 1);
        CHECK_EQ(GameLoop::timer_count(), 0);
    }
}

TEST_CASE("ThreadTimer: pause keeps the remaining time, and only affects an active timer") {
    int fired = 0;
    {
        ThreadTimer timer;
        auto t0 = Clock::now();
        timer.setTimeout([&] { fired++; }, 1000);
        timer.pause();
        CHECK_EQ(GameLoop::timer_count(), 0);
        GameLoop::run_due(t0 + milliseconds(5000));
        CHECK_EQ(fired, 0);

        auto t1 = Clock::now();
        timer.resume();
        GameLoop::run_due(t1 + milliseconds(500));
        CHECK_EQ(fired, 0);
        GameLoop::run_due(t1 + milliseconds(1050));
        CHECK_EQ(fired, 1);

        // Inactive (the timeout fired): pause and resume do nothing
        timer.pause();
        timer.resume();
        CHECK_EQ(GameLoop::timer_count(), 0);

        // A timer set while paused waits for resume(), as before
        timer.setInterval([&] { fired++; }, 100);
        timer.pause();
        timer.setInterval([&] { fired += 10; }, 100);
        CHECK_EQ(GameLoop::timer_count(), 0);
        auto t2 = Clock::now();
        timer.resume();
        GameLoop::run_due(t2 + milliseconds(150));
        CHECK_EQ(fired, 11);

        // clear() also resets the pause
        timer.pause();
        timer.clear();
        timer.setTimeout([&] { fired++; }, 100);
        CHECK_EQ(GameLoop::timer_count(), 1);
    }
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("GameLoop: idles with no timers registered, runs fast while any is") {
    CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);
    {
        ThreadTimer slow;  // a 1 s timer (the leaderboard) still needs the fast cadence
        slow.setInterval([] {}, 1 SECONDS);
        CHECK_EQ(GameLoop::resolution(), LOOP_RESOLUTION);

        // A paused game has nothing due until resume() re-arms it
        slow.pause();
        CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);
        slow.resume();
        CHECK_EQ(GameLoop::resolution(), LOOP_RESOLUTION);

        slow.clear();
        CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);
        slow.setTimeout([] {}, 100);
        CHECK_EQ(GameLoop::resolution(), LOOP_RESOLUTION);
    }
    CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);
}

TEST_CASE("GameLoop: in_timer_callback is set only while a ThreadTimer callback runs") {
    bool inside = false;
    ThreadTimer timer;
    auto t0 = Clock::now();
    timer.setTimeout([&] { inside = GameLoop::in_timer_callback(); }, 10);
    CHECK_FALSE(GameLoop::in_timer_callback());
    GameLoop::run_due(t0 + milliseconds(100));
    CHECK(inside);
    CHECK_FALSE(GameLoop::in_timer_callback());
}
