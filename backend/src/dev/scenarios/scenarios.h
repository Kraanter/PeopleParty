#ifndef PEOPLEPARTY_BACKEND_SCENARIOS_H
#define PEOPLEPARTY_BACKEND_SCENARIOS_H

#include <string>
#include <vector>

#include "../scenario.h"

// Every scenario, one per minigame (each defined in its game's file in this folder). They are the
// regression baseline for Phase 3: a round conversion must keep their placements.
const std::vector<Scenario>& all_scenarios();
// nullptr for an unknown name
const Scenario* find_scenario(const std::string& name);

Scenario business_bailout_basic();
Scenario crazy_counting_basic();
Scenario highway_hustle_basic();
Scenario launch_party_basic();
Scenario marble_mania_basic();
Scenario memory_mixer_basic();
Scenario right_on_time_basic();
Scenario rps_bracket_basic();
Scenario shell_shuffle_basic();
Scenario teambased_pong_basic();
Scenario unscrambled_basic();

#endif //PEOPLEPARTY_BACKEND_SCENARIOS_H
