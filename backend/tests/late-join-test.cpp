#include <doctest/doctest.h>

#include <vector>

#include "test-party.h"

// A player who joins while a minigame shows its introduction. Joining isn't blocked mid-minigame,
// and a registry's max_players is only checked when a game is chosen (Game::next_state), so a game
// can start its play with more players than its maximum.

TEST_CASE("highway_hustle: a 13th player who joins during the introduction gets a start lane") {
    const int live_before = GameState::live_count();
    {
        TestParty test(12, "highway_hustle", 1);
        test.send(test.host, TestParty::start_game_message());
        auto* minigame = dynamic_cast<MiniGame*>(test.state());
        REQUIRE(minigame != nullptr);
        REQUIRE(minigame->stage() == MiniGameStage::INTRODUCTION);

        // on_start() takes the clients after the introduction, the late joiner included
        std::vector<Client*> players = test.players;
        players.push_back(client_repository.CreateClient("bot13", test.party));

        REQUIRE(test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 10 MINUTES));
        check_everyone_placed(test, players);
    }
    CHECK_EQ(GameState::live_count(), live_before);
}
