#ifndef THREAD_TIMER_H
#define THREAD_TIMER_H

#include <algorithm>
#include <iostream>
#include <chrono>
#include <functional>

#include "game_loop.h"

// Despite the name there are no threads: callbacks run on the uWS loop thread, dispatched by
// GameLoop. The name and API are kept so the minigames didn't have to change; Phase 2b of
// docs/backend-infrastructure-plan.md deletes this class.
//
// Every set* registers under a fresh GameLoop id and drops the previous registration, so a cleared
// or replaced timer can never fire its old callback again.
class ThreadTimer
{
public:
	ThreadTimer() = default;
	// The registered callback captures `this`
	ThreadTimer(const ThreadTimer&) = delete;
	ThreadTimer& operator=(const ThreadTimer&) = delete;
	~ThreadTimer() { clear(); }
	void setInterval(std::function<void()> ptr, int timer);
	void setTimeout(std::function<void()> ptr, int timer);
	void clear();
	void pause();
	void resume();
private:
	void set(std::function<void()> ptr, int timer, bool repeat);
	void arm(int delay);
	void fire();
private:
	std::function<void()> handler;
	int interval = 0;
	bool repeat = false;
	bool active = false;
	bool paused = false;
	int paused_remaining = 0;
	LoopTimerId id = 0;
};

inline void ThreadTimer::setInterval(std::function<void()> ptr, int timer)
{
	set(std::move(ptr), std::max(timer, 1), true);
}

inline void ThreadTimer::setTimeout(std::function<void()> ptr, int timer)
{
	set(std::move(ptr), std::max(timer, 0), false);
}

inline void ThreadTimer::set(std::function<void()> ptr, int timer, bool repeat)
{
	assert_loop_thread();
	GameLoop::remove(id);
	id = 0;
	handler = std::move(ptr);
	interval = timer;
	this->repeat = repeat;
	active = true;

	// As before: a timer set while it is paused waits for resume()
	if (paused) {
		paused_remaining = interval;
		return;
	}
	arm(interval);
}

inline void ThreadTimer::arm(int delay)
{
	id = GameLoop::add([this]() { fire(); }, delay, repeat ? interval : 0);
}

inline void ThreadTimer::fire()
{
	if (!repeat) {
		// GameLoop already dropped the one-shot registration. Reset first so the handler can re-arm.
		id = 0;
		active = false;
	}
	// A copy: the handler may call set* on this timer, which replaces `handler`
	std::function<void()> current = handler;
	if (current) current();
}

inline void ThreadTimer::clear()
{
	GameLoop::remove(id);
	id = 0;
	active = false;
	paused = false;
}

inline void ThreadTimer::pause()
{
	if (!active || paused) return;
	paused = true;
	paused_remaining = GameLoop::remaining(id);
	GameLoop::remove(id);
	id = 0;
}

inline void ThreadTimer::resume()
{
	if (!active || !paused) return;
	paused = false;
	arm(paused_remaining);
	std::cout << "Resumed" << std::endl;
}

#endif //THREAD_TIMER_H
