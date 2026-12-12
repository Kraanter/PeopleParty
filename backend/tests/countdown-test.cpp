#include <doctest/doctest.h>

#include "../src/util/countdown.h"

TEST_CASE("Countdown: a public countdown ticks down, expires at 0 and reports itself") {
    Countdown countdown;
    countdown.start(1000);
    CHECK_FALSE(countdown.expired());
    CHECK_EQ(countdown.remaining(), 1000);
    CHECK_EQ(countdown.public_time_left(), 1000);
    CHECK_EQ(countdown.public_duration(), 1000);

    countdown.tick(400);
    CHECK_EQ(countdown.public_time_left(), 600);
    CHECK_FALSE(countdown.expired());

    // Overshoot clamps to 0, and it stays expired until restarted
    countdown.tick(700);
    CHECK_EQ(countdown.remaining(), 0);
    CHECK(countdown.expired());
    countdown.tick(100);
    CHECK(countdown.expired());
    CHECK_EQ(countdown.public_time_left(), 0);

    countdown.start(500);
    CHECK_FALSE(countdown.expired());
    CHECK_EQ(countdown.public_duration(), 500);
}

TEST_CASE("Countdown: a hidden countdown expires normally but reports -1") {
    Countdown countdown;
    countdown.start_hidden(300);
    CHECK_EQ(countdown.public_time_left(), -1);
    CHECK_EQ(countdown.public_duration(), -1);
    CHECK_EQ(countdown.remaining(), 300);

    countdown.tick(300);
    CHECK(countdown.expired());
    CHECK_EQ(countdown.public_time_left(), -1);
}

TEST_CASE("Countdown: stopped (and new) countdowns never expire and report -1") {
    Countdown fresh;
    CHECK_FALSE(fresh.expired());
    CHECK_EQ(fresh.public_time_left(), -1);
    fresh.tick(10000);
    CHECK_FALSE(fresh.expired());

    Countdown stopped;
    stopped.start(100);
    stopped.stop();
    stopped.tick(1000);
    CHECK_FALSE(stopped.expired());
    CHECK_EQ(stopped.remaining(), 0);
    CHECK_EQ(stopped.public_time_left(), -1);
    CHECK_EQ(stopped.public_duration(), -1);
}
