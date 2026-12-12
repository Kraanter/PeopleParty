#include "game_loop.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <thread>
#include <utility>
#include <vector>

#include <libusockets.h>
#include <uWebSockets/Loop.h>

#include "globals.h"

namespace {

struct LoopTimer {
    std::function<void()> callback;
    GameLoop::Clock::time_point next_due;
    int repeat_ms;  // 0 = one-shot
};

struct LoopTask {
    void (*task)();
    int interval_ms;
    GameLoop::Clock::time_point next_due;
};

// Never destroyed, so a Game destroyed during static destruction can still unregister its ticker
std::map<LoopTimerId, LoopTimer>& timers() {
    static auto* registry = new std::map<LoopTimerId, LoopTimer>();
    return *registry;
}

std::vector<LoopTask>& tasks() {
    static auto* list = new std::vector<LoopTask>();
    return *list;
}

LoopTimerId next_id = 1;
int callback_depth = 0;
int run_depth = 0;  // > 0 while run_due runs
GameLoop::Clock::time_point current_wake;  // the `now` of the run_due in progress
bool test_now_set = false;
GameLoop::Clock::time_point test_now;
std::thread::id loop_thread;  // default (no thread) until start()
us_timer_t* loop_timer = nullptr;  // null until start(), and in Tests
int armed_resolution = 0;

std::chrono::milliseconds ms(int value) { return std::chrono::milliseconds(value); }

void wake(us_timer_t*);

// Re-arms the one loop timer when the wanted resolution changed. Re-arming (us_timer_set) is safe
// at any time, also from inside wake(): only closing a timer is the kqueue hazard.
void apply_resolution() {
    if (loop_timer == nullptr) return;
    int wanted = GameLoop::resolution();
    if (wanted == armed_resolution) return;
    armed_resolution = wanted;
    us_timer_set(loop_timer, wake, wanted, wanted);
    std::cout << "GameLoop: " << (wanted == LOOP_RESOLUTION ? "timers running" : "no timers")
              << ", waking every " << wanted << " ms" << std::endl;
}

void wake(us_timer_t*) {
    auto wake_start = GameLoop::Clock::now();
    GameLoop::run_due(wake_start);

    auto took = std::chrono::duration_cast<std::chrono::milliseconds>(GameLoop::Clock::now() - wake_start).count();
    if (took > SLOW_WAKE_WARNING) {
        std::cout << "GameLoop: slow wake, " << took << " ms (" << party_repository.GetParties().size()
                  << " parties, " << timers().size() << " timers)" << std::endl;
    }

    // The last timer is gone: idle until one is registered again (add() switches back at once)
    apply_resolution();
}

}  // namespace

void GameLoop::start() {
    if (loop_timer != nullptr) return;
    loop_thread = std::this_thread::get_id();

    // Loop::get() is this thread's uWS loop, the one the App runs on
    loop_timer = us_create_timer((us_loop_t*) uWS::Loop::get(), 0, 0);
    apply_resolution();
}

void GameLoop::every(int interval_ms, void (*task)()) {
    assert_loop_thread();
    tasks().push_back({task, interval_ms, Clock::now() + ms(interval_ms)});
}

LoopTimerId GameLoop::add(std::function<void()> callback, int delay_ms, int repeat_ms) {
    assert_loop_thread();
    LoopTimerId id = next_id++;
    timers().emplace(id, LoopTimer{std::move(callback), wake_time() + ms(std::max(delay_ms, 0)), std::max(repeat_ms, 0)});
    // Leave idle right away, not at the next idle wake, so this timer is never late
    apply_resolution();
    return id;
}

void GameLoop::remove(LoopTimerId id) {
    assert_loop_thread();
    if (id == 0) return;
    timers().erase(id);
}

void GameLoop::run_due(Clock::time_point now) {
    auto& registry = timers();
    Clock::time_point outer_wake = current_wake;
    current_wake = now;
    run_depth++;

    // Snapshot first: callbacks add, clear and destroy timers while we dispatch
    std::vector<std::pair<Clock::time_point, LoopTimerId>> due;
    for (auto& [id, timer] : registry) {
        if (timer.next_due <= now) due.emplace_back(timer.next_due, id);
    }
    std::sort(due.begin(), due.end());

    for (auto& [_, id] : due) {
        for (int firing = 0; firing < MAX_CATCHUP_FIRINGS; firing++) {
            // Re-resolve every time: an earlier callback may have cleared or destroyed this timer
            auto it = registry.find(id);
            if (it == registry.end() || it->second.next_due > now) break;

            // Run a local copy: a callback that clears its own timer erases the entry it lives in
            std::function<void()> callback;
            bool one_shot = it->second.repeat_ms == 0;
            if (one_shot) {
                callback = std::move(it->second.callback);
                registry.erase(it);
            } else {
                callback = it->second.callback;
                it->second.next_due += ms(it->second.repeat_ms);
            }

            callback_depth++;
            callback();
            callback_depth--;

            if (one_shot) break;
        }

        // Still behind after the catch-up cap: drop the backlog instead of firing in a burst
        auto it = registry.find(id);
        if (it != registry.end() && it->second.repeat_ms > 0 && it->second.next_due <= now) {
            it->second.next_due = now + ms(it->second.repeat_ms);
        }
    }

    // Built-in tasks run outside callback_depth: the sweep may end parties
    for (std::size_t i = 0; i < tasks().size(); i++) {
        LoopTask& task = tasks()[i];
        if (task.next_due > now) continue;
        task.next_due += ms(task.interval_ms);
        if (task.next_due <= now) task.next_due = now + ms(task.interval_ms);
        void (*run)() = task.task;  // the reference may dangle if the task registers another
        run();
    }

    run_depth--;
    current_wake = outer_wake;
}

GameLoop::Clock::time_point GameLoop::wake_time() {
    if (run_depth > 0) return current_wake;
    return test_now_set ? test_now : Clock::now();
}

void GameLoop::set_test_now(Clock::time_point now) {
    test_now_set = true;
    test_now = now;
}

void GameLoop::clear_test_now() {
    test_now_set = false;
}

std::size_t GameLoop::timer_count() {
    return timers().size();
}

int GameLoop::resolution() {
    return timers().empty() ? IDLE_RESOLUTION : LOOP_RESOLUTION;
}

bool GameLoop::in_timer_callback() {
    return callback_depth > 0;
}

bool GameLoop::on_loop_thread() {
    return loop_thread == std::thread::id() || loop_thread == std::this_thread::get_id();
}
