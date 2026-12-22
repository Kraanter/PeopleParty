#include <doctest/doctest.h>

#include "test-party.h"

// Whole-party state flows on virtual time (docs/archive/backend-infrastructure-plan.md, Phase 2a): the
// order of the states, the leaderboard's countdown and pause, and that every finished state is
// deleted (GameState::live_count()).

TEST_CASE("Game: lobby → minigame → leaderboard → minigame → podium → lobby, freeing every state") {
    const int live_before = GameState::live_count();
    {
        TestParty test(2, "rps_bracket", 2);
        REQUIRE(state_is<PartyPrep>(test.state()));
        CHECK_EQ(GameState::live_count(), live_before + 1);

        // The start is applied right after the input: the lobby is gone
        test.send(test.host, TestParty::start_game_message());
        REQUIRE(state_is<MiniGame>(test.state()));
        CHECK_EQ(GameState::live_count(), live_before + 1);
        CHECK_EQ(test.party->settings->current_round, 1);

        // Idle players: intro 7 s, a 12 s match decided by a coin flip, 5 s results
        REQUIRE(test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 60 SECONDS));
        CHECK_EQ(GameState::live_count(), live_before + 1);
        CHECK_EQ(test.state()->countdown.public_time_left(), 10 SECONDS);
        CHECK_EQ(test.state()->countdown.public_duration(), 10 SECONDS);
        CHECK_FALSE(test.party->settings->game_finished);
        // The leaderboard's tick is the only timer: the finished minigame's are gone with it
        CHECK_EQ(GameLoop::timer_count(), 1);

        test.run_for(1 SECONDS);
        CHECK_EQ(test.state()->countdown.public_time_left(), 9 SECONDS);

        // Paused: no tick registered, the countdown holds
        test.send(test.host, TestParty::pause_message(true));
        CHECK(test.state()->paused);
        CHECK_EQ(GameLoop::timer_count(), 0);
        CHECK_EQ(GameLoop::resolution(), IDLE_RESOLUTION);
        test.run_for(3 SECONDS);
        CHECK_EQ(test.state()->countdown.public_time_left(), 9 SECONDS);

        test.send(test.host, TestParty::pause_message(false));
        CHECK_EQ(GameLoop::timer_count(), 1);
        CHECK_EQ(GameLoop::resolution(), LOOP_RESOLUTION);
        test.run_for(2 SECONDS);
        CHECK_EQ(test.state()->countdown.public_time_left(), 7 SECONDS);

        // The host skips: round 2 starts right after the input
        test.send(test.host, TestParty::leaderboard_skip_message());
        REQUIRE(state_is<MiniGame>(test.state()));
        CHECK_EQ(GameState::live_count(), live_before + 1);
        CHECK_EQ(test.party->settings->current_round, 2);

        // The last round ends on the podium
        REQUIRE(test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 60 SECONDS));
        CHECK(test.party->settings->game_finished);
        CHECK_EQ(test.state()->countdown.public_time_left(), 120 SECONDS);

        // ... and then back to the lobby, with nothing left ticking
        REQUIRE(test.run_until([&] { return state_is<PartyPrep>(test.state()); }, 125 SECONDS));
        CHECK_EQ(GameState::live_count(), live_before + 1);
        CHECK_EQ(GameLoop::timer_count(), 0);
        CHECK_EQ(test.state()->countdown.public_time_left(), -1);
        CHECK_EQ(test.party->settings->current_round, 0);
        CHECK_FALSE(test.party->settings->game_finished);
        CHECK_EQ(test.party->settings->number_of_rounds, 2);
    }
    CHECK_EQ(GameState::live_count(), live_before);
    CHECK_EQ(GameLoop::timer_count(), 0);
}

TEST_CASE("Game: a minigame skipped for its player count doesn't add a round") {
    const int live_before = GameState::live_count();
    {
        // highway_hustle needs 2 players: with 1 it is skipped, and with nothing left to play the
        // party goes straight to the podium
        TestParty test(1, "highway_hustle", 3);
        test.send(test.host, TestParty::start_game_message());
        REQUIRE(state_is<Leaderboard>(test.state()));
        CHECK(test.party->settings->game_finished);
        CHECK_EQ(test.party->settings->number_of_rounds, 3);
        CHECK_EQ(test.party->settings->current_round, 0);
        CHECK_EQ(GameState::live_count(), live_before + 1);

        REQUIRE(test.run_until([&] { return state_is<PartyPrep>(test.state()); }, 125 SECONDS));
        CHECK_EQ(test.party->settings->number_of_rounds, 3);
    }
    CHECK_EQ(GameState::live_count(), live_before);
}

TEST_CASE("Game: input after a state finished goes to the next state, not the finished one") {
    TestParty test(2, "rps_bracket", 2);
    test.send(test.host, TestParty::start_game_message());
    REQUIRE(test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 60 SECONDS));

    // Two skips in a row: the first finishes the leaderboard and round 2 is installed right after
    // it, so the second reaches that minigame (which ignores leaderboard input) instead of finishing
    // the deleted leaderboard again
    test.send(test.host, TestParty::leaderboard_skip_message());
    GameState* round_two = test.state();
    REQUIRE(state_is<MiniGame>(round_two));
    test.send(test.host, TestParty::leaderboard_skip_message());
    CHECK_EQ(test.state(), round_two);
    CHECK_EQ(test.party->settings->current_round, 2);
}
