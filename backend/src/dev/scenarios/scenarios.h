#ifndef PEOPLEPARTY_BACKEND_SCENARIOS_H
#define PEOPLEPARTY_BACKEND_SCENARIOS_H

#include <string>
#include <vector>

#include "../scenario.h"

// Every scenario (each defined in its game's file in this folder): per finished minigame a
// <key>_basic (4 players) and a <key>_crowd (the crowd roster, docs/ui-requirements.md §2). They are
// the regression baseline for any change to a game's logic, and the fixtures of the frontend
// visual suite (PP_SCENARIO_RECORD, tests/scenario-test.cpp).
const std::vector<Scenario>& all_scenarios();
// nullptr for an unknown name
const Scenario* find_scenario(const std::string& name);

Scenario business_bailout_basic();
Scenario business_bailout_crowd();
Scenario crazy_counting_basic();
Scenario crazy_counting_crowd();
Scenario highway_hustle_basic();
Scenario highway_hustle_crowd();
Scenario launch_party_basic();
Scenario launch_party_crowd();
Scenario marble_mania_basic();
Scenario marble_mania_crowd();
Scenario memory_mixer_basic();
Scenario memory_mixer_crowd();
Scenario right_on_time_basic();
Scenario right_on_time_crowd();
Scenario rps_bracket_basic();
Scenario rps_bracket_crowd();
Scenario shell_shuffle_basic();
Scenario shell_shuffle_crowd();
Scenario teambased_pong_basic();
Scenario teambased_pong_crowd();
Scenario unscrambled_basic();

#endif //PEOPLEPARTY_BACKEND_SCENARIOS_H
