#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "test-party.h"

// Every minigame played start to finish by players that never send input, on virtual time. It
// catches a stage machine that hangs, a state that leaks a ticker and a finished state that isn't
// freed, in seconds instead of a sanitizer sweep. It sits next to the scenarios (scenario-test.cpp),
// which play scripted games and check outcomes: idle players are their own path (no input at all,
// every game must still end), and these runs aren't seeded, so they vary from run to run.

namespace {

// Starts `game` with a host and `players` idle players, plays it on 5 ms wakes until the party is
// back in the lobby (the host skips the podium), and checks the screens and the cleanup.
// Returns the screens seen, in order.
std::vector<std::string> play_idle(const std::string& game, int players, bool hidden_while_playing = false) {
    const int live_before = GameState::live_count();
    std::vector<std::string> screens;
    {
        TestParty test(players, game, 1);
        test.send(test.host, TestParty::start_game_message());
        REQUIRE(state_is<MiniGame>(test.state()));

        screens.push_back(screen_of(test.state()));
        bool back_in_lobby = test.run_until([&] {
            GameState* state = test.state();
            std::string now = screen_of(state);
            if (now != screens.back()) screens.push_back(now);

            if (hidden_while_playing && now == "PLAYING") {
                CHECK_EQ(state->countdown.public_time_left(), -1);
            }
            // Only one ticker per party, whatever the state does
            CHECK(GameLoop::timer_count() <= 1);
            if (now == "Leaderboard") test.send(test.host, TestParty::leaderboard_skip_message());
            return now == "PartyPrep";
        }, 10 MINUTES);
        CAPTURE(join_screens(screens));
        REQUIRE(back_in_lobby);

        // Nothing left ticking, and only the new lobby alive
        CHECK_EQ(GameLoop::timer_count(), 0);
        CHECK_EQ(GameState::live_count(), live_before + 1);
    }
    CHECK_EQ(GameState::live_count(), live_before);
    CHECK_EQ(GameLoop::timer_count(), 0);
    return screens;
}

}  // namespace

TEST_CASE("Idle minigame: business_bailout (the crash point stays hidden)") {
    CHECK_EQ(play_idle("business_bailout", 4, true), PLAYED);
}

TEST_CASE("Idle minigame: crazy_counting") {
    CHECK_EQ(play_idle("crazy_counting", 4), PLAYED);
}

TEST_CASE("Idle minigame: highway_hustle") {
    CHECK_EQ(play_idle("highway_hustle", 4), PLAYED_WITH_LINGER);
}

TEST_CASE("Idle minigame: launch_party") {
    CHECK_EQ(play_idle("launch_party", 4), PLAYED);
}

TEST_CASE("Idle minigame: marble_mania") {
    CHECK_EQ(play_idle("marble_mania", 4), PLAYED_WITH_LINGER);
}

TEST_CASE("Idle minigame: memory_mixer") {
    CHECK_EQ(play_idle("memory_mixer", 4), PLAYED);
}

TEST_CASE("Idle minigame: right_on_time") {
    CHECK_EQ(play_idle("right_on_time", 4), PLAYED);
}

TEST_CASE("Idle minigame: rps_bracket") {
    CHECK_EQ(play_idle("rps_bracket", 4), PLAYED);
    // An odd count gives one player a bye
    CHECK_EQ(play_idle("rps_bracket", 3), PLAYED);
}

TEST_CASE("Idle minigame: shell_shuffle") {
    CHECK_EQ(play_idle("shell_shuffle", 4), PLAYED);
}

TEST_CASE("Idle minigame: teambased_pong") {
    CHECK_EQ(play_idle("teambased_pong", 4), PLAYED);
}

TEST_CASE("Idle minigame: unscrambled") {
    CHECK_EQ(play_idle("unscrambled", 4), PLAYED);
}
