#include <doctest/doctest.h>

#include <set>
#include <string>
#include <vector>

#include "minigame-test-cases.h"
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

TEST_CASE("Idle minigame") {
    for (const MiniGameTestCase& c : minigame_test_cases()) {
        SUBCASE(c.key.c_str()) {
            CHECK_EQ(play_idle(c.key, c.players, c.hidden_while_playing), c.screens);
        }
    }
}

TEST_CASE("Idle minigame: rps_bracket with an odd player count (one player gets a bye)") {
    CHECK_EQ(play_idle("rps_bracket", 3), PLAYED);
}

// A new minigame adds a row to tests/minigame-test-cases.h, like its scenario (scenario-test.cpp)
TEST_CASE("Every registered minigame has a test row, and every row a registered minigame") {
    std::set<std::string> rows;
    for (const MiniGameTestCase& c : minigame_test_cases()) {
        CHECK_MESSAGE(find_minigame(c.key) != nullptr, "test row " << c.key << " is not a registered minigame");
        CHECK_MESSAGE(rows.insert(c.key).second, "minigame " << c.key << " has two test rows");
    }
    for (const MiniGameRegistration& registration : minigame_registry()) {
        CHECK_MESSAGE(rows.count(registration.key) == 1,
                      "minigame " << std::string(registration.key) << " has no row in tests/minigame-test-cases.h");
    }
}
