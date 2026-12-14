#ifndef PEOPLEPARTY_BACKEND_MINIGAME_TEST_CASES_H
#define PEOPLEPARTY_BACKEND_MINIGAME_TEST_CASES_H

#include <string>
#include <vector>

#include "test-party.h"

// How minigame-idle-test.cpp and player-removed-test.cpp play each registered minigame: one row per
// registry entry, alphabetical by key. A new minigame adds its row here; "Every registered minigame
// has a test row" (minigame-idle-test.cpp) fails without it.
struct MiniGameTestCase {
    std::string key;                            // the registry key (snake_case folder name)
    std::vector<std::string> screens = PLAYED;  // PLAYED_WITH_LINGER for a game that ends with end_game(linger)
    bool hidden_while_playing = false;          // the countdown must report -1 throughout PLAYING
    int players = 4;                            // must fit the registry entry's player bounds
};

inline const std::vector<MiniGameTestCase>& minigame_test_cases() {
    static const std::vector<MiniGameTestCase> cases = {
        {.key = "business_bailout", .hidden_while_playing = true},  // the crash point stays hidden
        {.key = "crazy_counting"},
        {.key = "highway_hustle", .screens = PLAYED_WITH_LINGER},
        {.key = "launch_party"},
        {.key = "marble_mania", .screens = PLAYED_WITH_LINGER},
        {.key = "memory_mixer"},
        {.key = "right_on_time"},
        {.key = "rps_bracket"},
        {.key = "shell_shuffle"},
        {.key = "teambased_pong"},
        {.key = "unscrambled"},
    };
    return cases;
}

#endif //PEOPLEPARTY_BACKEND_MINIGAME_TEST_CASES_H
