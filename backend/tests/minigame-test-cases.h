#ifndef PEOPLEPARTY_BACKEND_MINIGAME_TEST_CASES_H
#define PEOPLEPARTY_BACKEND_MINIGAME_TEST_CASES_H

#include <string>
#include <vector>

#include "test-party.h"

// The stress party size (docs/ui-requirements.md §2)
inline constexpr int STRESS_PLAYERS = 32;

// How minigame-idle-test.cpp and player-removed-test.cpp play each registered minigame: one row per
// finished registry entry (no local_only), alphabetical by key. A game gets its row once it's
// finished; "Every finished minigame has a test row" (minigame-idle-test.cpp) fails without it.
struct MiniGameTestCase {
    std::string key;                            // the registry key (snake_case folder name)
    std::vector<std::string> screens = PLAYED;  // PLAYED_WITH_LINGER for a game that ends with end_game(linger)
    bool hidden_while_playing = false;          // the countdown must report -1 throughout PLAYING
    int players = 4;                            // must fit the registry entry's player bounds
    // The idle and removed-player runs again with this many players: 32 (docs/ui-requirements.md
    // §2, "must work"), or 0 when the entry's maximum is lower or the game is local_only
    int players_stress = STRESS_PLAYERS;
};

inline const std::vector<MiniGameTestCase>& minigame_test_cases() {
    static const std::vector<MiniGameTestCase> cases = {
        {.key = "business_bailout", .hidden_while_playing = true},  // the crash point stays hidden
        {.key = "crazy_counting", .screens = PLAYED_WITH_LINGER},
        {.key = "highway_hustle", .screens = PLAYED_WITH_LINGER, .players_stress = 0},  // at most 12 players
        {.key = "launch_party"},
        {.key = "marble_mania", .screens = PLAYED_WITH_LINGER},
        {.key = "memory_mixer"},
        {.key = "right_on_time"},
        {.key = "rps_bracket"},
        {.key = "shell_shuffle"},
        {.key = "teambased_pong"},
        {.key = "unscrambled", .players_stress = 0},  // local_only; its row stays while it passes
    };
    return cases;
}

#endif //PEOPLEPARTY_BACKEND_MINIGAME_TEST_CASES_H
