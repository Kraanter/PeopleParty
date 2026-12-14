#ifndef PEOPLEPARTY_BACKEND_MINIGAME_REGISTRY_H
#define PEOPLEPARTY_BACKEND_MINIGAME_REGISTRY_H

#include <string_view>
#include <vector>

class Game;
class MiniGame;

// One minigame: everything the server needs to list, queue and build it. An aggregate, so a
// registry entry names only what differs from the defaults (designated initializers, in this order).
struct MiniGameRegistration {
    const char* key = nullptr;   // the snake_case folder name, which is also the settings key
    int min_players = 1;         // non-host players; sent to the host in FBMiniGameSetting
    int max_players = -1;        // -1 = no limit
    bool local_only = false;     // listed only for a host on localhost (an unfinished game)
    MiniGame* (*create)(Game*) = nullptr;

    bool fits(int player_count) const
    {
        return player_count >= min_players && (max_players == -1 || player_count <= max_players);
    }
};

// Every minigame, alphabetical by key: also the order of the host's settings list.
// The only place a minigame is registered; see minigame_registry.cpp.
const std::vector<MiniGameRegistration>& minigame_registry();

// nullptr for an unknown key
const MiniGameRegistration* find_minigame(std::string_view key);

#endif //PEOPLEPARTY_BACKEND_MINIGAME_REGISTRY_H
