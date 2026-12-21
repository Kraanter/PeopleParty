#include "minigame_registry.h"

// The only file that includes every minigame header
#include "business_bailout/business_bailout_minigame.h"
#include "crazy_counting/crazycounting_mini_game.h"
#include "highway_hustle/highway_hustle_mini_game.h"
#include "launch_party/launch_party_mini_game.h"
#include "marble_mania/marble_mania_mini_game.h"
#include "memory_mixer/memorymixer_mini_game.h"
#include "right_on_time/right_on_time_mini_game.h"
#include "rps_bracket/rps_bracket_minigame.h"
#include "shell_shuffle/shell_shuffle_mini_game.h"
#include "teambased_pong/teambased_pong_minigame.h"
#include "unscrambled/unscrambled_mini_game.h"

namespace {

template <typename T>
MiniGame* make(Game* game)
{
    return new T(game);
}

}  // namespace

const std::vector<MiniGameRegistration>& minigame_registry()
{
    // Built on first use, not at static initialization. A new minigame needs one entry here (one
    // line, alphabetical) and a scenario in src/dev/scenarios/; `npm run check:minigames` compares
    // this table with the minigame folders.
    static const std::vector<MiniGameRegistration> registry = {
        {.key = "business_bailout", .create = make<BusinessBailout_Minigame>},
        {.key = "crazy_counting", .create = make<CrazyCounting_MiniGame>},
        {.key = "highway_hustle", .min_players = 2, .max_players = 12, .create = make<HighwayHustle_MiniGame>},
        {.key = "launch_party", .create = make<LaunchParty_Minigame>},
        {.key = "marble_mania", .create = make<MarbleMania_MiniGame>},
        {.key = "memory_mixer", .create = make<MemoryMixer_MiniGame>},
        {.key = "right_on_time", .create = make<RightOnTime_Minigame>},
        {.key = "rps_bracket", .min_players = 2, .max_players = 64, .create = make<RPSBracket_MiniGame>},
        {.key = "shell_shuffle", .create = make<ShellShuffle_MiniGame>},
        {.key = "teambased_pong", .min_players = 2, .create = make<TeambasedPong_MiniGame>},
        {.key = "unscrambled", .local_only = true, .create = make<Unscrambled_MiniGame>},
    };
    return registry;
}

const MiniGameRegistration* find_minigame(std::string_view key)
{
    for (const MiniGameRegistration& registration : minigame_registry()) {
        if (key == registration.key) return &registration;
    }
    return nullptr;
}
