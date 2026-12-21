#include <doctest/doctest.h>

#include <cctype>
#include <set>
#include <string>
#include <vector>

#include "test-party.h"

// The minigame registry (src/minigames/minigame_registry.cpp, Phase 4): the one list of minigames
// that the settings, the queue and the constructors all come from.

namespace {

// Mirrors nameToCamelCase in frontend/src/stores/confettiStore.ts (and the check script)
std::string camel_case(const std::string& key) {
    std::string result;
    bool upper = false;
    for (char c : key) {
        if (c == '_' || c == '-') {
            upper = true;
        } else {
            result += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
            upper = false;
        }
    }
    return result;
}

std::vector<std::string> keys_of(const PartySettings& settings) {
    std::vector<std::string> keys;
    for (const MiniGameSettings& setting : settings.minigames) keys.push_back(setting.registration->key);
    return keys;
}

}  // namespace

TEST_CASE("Minigame registry: every entry is well formed and builds its own game") {
    TestParty test(1, "", 1);
    std::set<std::string> keys;
    for (const MiniGameRegistration& registration : minigame_registry()) {
        REQUIRE(registration.key != nullptr);
        const std::string key = registration.key;
        CAPTURE(key);
        CHECK(keys.insert(key).second);
        CHECK(registration.min_players >= 1);
        CHECK((registration.max_players == -1 || registration.max_players >= registration.min_players));
        CHECK_EQ(find_minigame(key), &registration);

        REQUIRE(registration.create != nullptr);
        MiniGame* minigame = registration.create(test.game());
        CHECK_EQ(minigame->get_camel_case_name(), camel_case(key));
        delete minigame;
    }
    CHECK_EQ(find_minigame("no_such_game"), nullptr);
}

TEST_CASE("Minigame registry: the settings list it, local_only games only on localhost") {
    std::vector<std::string> all;
    std::vector<std::string> remote;
    for (const MiniGameRegistration& registration : minigame_registry()) {
        all.push_back(registration.key);
        if (!registration.local_only) remote.push_back(registration.key);
    }

    PartySettings local_settings(true);
    CHECK_EQ(keys_of(local_settings), all);
    CHECK_EQ(local_settings.number_of_rounds, (int)all.size());

    PartySettings remote_settings(false);
    CHECK_EQ(keys_of(remote_settings), remote);
    CHECK_EQ(remote_settings.number_of_rounds, (int)remote.size());
    CHECK(remote.size() < all.size());  // unscrambled is local_only

    // A hidden minigame can't be switched on by name
    remote_settings.ToggleMiniGame("unscrambled", true);
    CHECK_EQ(keys_of(remote_settings), remote);

    CHECK(remote_settings.AnyMiniGameEnabled());
    for (const std::string& key : remote) remote_settings.ToggleMiniGame(key, false);
    CHECK_FALSE(remote_settings.AnyMiniGameEnabled());
}

TEST_CASE("Game: a queued minigame is constructed only when it's played") {
    const int live_before = GameState::live_count();
    {
        TestParty test(2, "crazy_counting", 2);
        test.party->settings->ToggleMiniGame("business_bailout", true);
        test.send(test.host, TestParty::start_game_message());
        REQUIRE(state_is<MiniGame>(test.state()));
        // Only the minigame being played exists: the other one is still a registry entry
        CHECK_EQ(GameState::live_count(), live_before + 1);
    }
    CHECK_EQ(GameState::live_count(), live_before);
}

TEST_CASE("Game: Start with no minigame enabled stays in the lobby") {
    const int live_before = GameState::live_count();
    {
        TestParty test(2, "", 1);
        test.send(test.host, TestParty::start_game_message());
        REQUIRE(state_is<PartyPrep>(test.state()));
        CHECK_EQ(GameState::live_count(), live_before + 1);
        CHECK_EQ(test.party->settings->current_round, 0);
        CHECK_EQ(GameLoop::timer_count(), 0);

        // Enabling a game makes Start work again
        test.party->settings->ToggleMiniGame("rps_bracket", true);
        test.send(test.host, TestParty::start_game_message());
        CHECK(state_is<MiniGame>(test.state()));
    }
    CHECK_EQ(GameState::live_count(), live_before);
}
