#ifndef PEOPLEPARTY_BACKEND_COUNTDOWN_H
#define PEOPLEPARTY_BACKEND_COUNTDOWN_H

#include <algorithm>

// The one time source a game state exposes. Game advances it by the state's fixed tick, and every
// message the state sends carries its public time-left (Message.timer).
//
// The time-left is public information: a phase whose length gives the answer away (a random
// wait, a secret end time) must use start_hidden(), which expires normally but reports -1.
class Countdown {
public:
    // Runs for duration_ms and reports its time-left to clients
    void start(int duration_ms) { begin(duration_ms, false); }
    // Runs for duration_ms, but reports -1: the duration is a secret
    void start_hidden(int duration_ms) { begin(duration_ms, true); }
    // No timer: reports -1 and never expires
    void stop()
    {
        running = false;
        hidden = false;
        duration = 0;
        left = 0;
    }

    void tick(int dt)
    {
        if (running) left = std::max(0, left - dt);
    }

    // True once a running countdown reached 0, until the next start() or stop()
    bool expired() const { return running && left == 0; }
    bool is_running() const { return running; }

    // For game logic: milliseconds left, 0 when stopped
    int remaining() const { return left; }

    // For clients: -1 when stopped or hidden
    int public_time_left() const { return visible() ? left : -1; }
    int public_duration() const { return visible() ? duration : -1; }

private:
    void begin(int duration_ms, bool hide)
    {
        running = true;
        hidden = hide;
        duration = std::max(0, duration_ms);
        left = duration;
    }
    bool visible() const { return running && !hidden; }

    bool running = false;
    bool hidden = false;
    int duration = 0;
    int left = 0;
};

#endif //PEOPLEPARTY_BACKEND_COUNTDOWN_H
