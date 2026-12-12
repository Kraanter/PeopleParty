#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "test-party.h"

// A player removed mid-game, the way the sweep removes one whose reconnect grace expired
// (ClientRepository::RemoveClient). The minigame may still hold that player's Client*, so the
// Client must stay alive until the party ends. Run on the ASan build, this catches any game that
// reads a removed player through a freed pointer.

namespace {

bool is_party_member(TestParty& test, Client* client) {
    auto clients = test.party->get_clients();
    return std::find(clients.begin(), clients.end(), client) != clients.end();
}

// Starts `game` with a host and `players` idle players, removes the first player 1 s into PLAYING,
// and plays on to the lobby (the host skips the podium). Returns the screens seen, in order.
std::vector<std::string> play_with_removal(const std::string& game, int players) {
    const int live_before = GameState::live_count();
    std::vector<std::string> screens;
    int removed_id = -1;
    {
        TestParty test(players, game, 1);
        test.send(test.host, TestParty::start_game_message());
        REQUIRE(state_is<MiniGame>(test.state()));
        screens.push_back(screen_of(test.state()));

        auto track = [&] {
            std::string now = screen_of(test.state());
            if (now != screens.back()) screens.push_back(now);
            if (now == "Leaderboard") test.send(test.host, TestParty::leaderboard_skip_message());
            return now;
        };

        REQUIRE(test.run_until([&] { return track() == "PLAYING"; }, 30 SECONDS));
        test.run_for(1 SECONDS);
        track();
        REQUIRE_EQ(screens.back(), "PLAYING");

        Client* removed = test.players[0];
        removed_id = removed->client_id;
        client_repository.RemoveClient(removed_id);

        // Gone from the party right away; only the game's own pointer may still refer to it
        CHECK(client_repository.Get(removed_id) == nullptr);
        CHECK_FALSE(is_party_member(test, removed));
        CHECK_EQ(test.game()->leaderboard.count(removed), 0);

        bool back_in_lobby = test.run_until([&] { return track() == "PartyPrep"; }, 10 MINUTES);
        CAPTURE(join_screens(screens));
        REQUIRE(back_in_lobby);

        // Never scored, and still no party member
        CHECK_EQ(test.game()->leaderboard.count(removed), 0);
        CHECK_FALSE(is_party_member(test, removed));
        CHECK_EQ(GameLoop::timer_count(), 0);
    }
    // Freed with its party
    CHECK_FALSE(client_repository.contains(removed_id));
    CHECK_EQ(GameState::live_count(), live_before);
    return screens;
}

}  // namespace

TEST_CASE("Removed player: business_bailout") {
    CHECK_EQ(play_with_removal("business_bailout", 4), PLAYED);
}

TEST_CASE("Removed player: crazy_counting") {
    CHECK_EQ(play_with_removal("crazy_counting", 4), PLAYED);
}

TEST_CASE("Removed player: highway_hustle") {
    CHECK_EQ(play_with_removal("highway_hustle", 4), PLAYED_WITH_LINGER);
}

TEST_CASE("Removed player: launch_party") {
    CHECK_EQ(play_with_removal("launch_party", 4), PLAYED);
}

TEST_CASE("Removed player: marble_mania") {
    CHECK_EQ(play_with_removal("marble_mania", 4), PLAYED_WITH_LINGER);
}

TEST_CASE("Removed player: memory_mixer") {
    CHECK_EQ(play_with_removal("memory_mixer", 4), PLAYED);
}

TEST_CASE("Removed player: right_on_time") {
    CHECK_EQ(play_with_removal("right_on_time", 4), PLAYED);
}

TEST_CASE("Removed player: rps_bracket") {
    CHECK_EQ(play_with_removal("rps_bracket", 4), PLAYED);
    CHECK_EQ(play_with_removal("rps_bracket", 2), PLAYED);
}

TEST_CASE("Removed player: shell_shuffle") {
    CHECK_EQ(play_with_removal("shell_shuffle", 4), PLAYED);
}

TEST_CASE("Removed player: teambased_pong") {
    CHECK_EQ(play_with_removal("teambased_pong", 4), PLAYED);
}

TEST_CASE("Removed player: unscrambled") {
    CHECK_EQ(play_with_removal("unscrambled", 4), PLAYED);
}

TEST_CASE("Removed player: an RPS match against a removed player is forfeited at once") {
    TestParty test(2, "rps_bracket", 1);
    test.send(test.host, TestParty::start_game_message());
    auto stage = [&] {
        auto minigame = dynamic_cast<MiniGame*>(test.state());
        return minigame ? minigame->stage() : MiniGameStage::INTRODUCTION;
    };
    REQUIRE(test.run_until([&] { return stage() == MiniGameStage::PLAYING; }, 30 SECONDS));
    test.run_for(1 SECONDS);
    REQUIRE(stage() == MiniGameStage::PLAYING);

    client_repository.RemoveClient(test.players[0]->client_id);

    // The 12 s match ends on the next 500 ms tick, and the game on the tick after: not a coin flip
    // between an idle player and a gone one when the match times out
    CHECK(test.run_until([&] { return stage() == MiniGameStage::RESULT; }, 1500 MILLISECONDS));
}
