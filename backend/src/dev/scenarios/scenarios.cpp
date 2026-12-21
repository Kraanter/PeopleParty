#include "scenarios.h"

const std::vector<Scenario>& all_scenarios() {
    // Built on first use, not at static initialization
    static const std::vector<Scenario> scenarios = {
        business_bailout_basic(),
        business_bailout_crowd(),
        crazy_counting_basic(),
        crazy_counting_crowd(),
        highway_hustle_basic(),
        highway_hustle_crowd(),
        launch_party_basic(),
        launch_party_crowd(),
        marble_mania_basic(),
        marble_mania_crowd(),
        memory_mixer_basic(),
        memory_mixer_crowd(),
        right_on_time_basic(),
        right_on_time_crowd(),
        rps_bracket_basic(),
        rps_bracket_crowd(),
        shell_shuffle_basic(),
        shell_shuffle_crowd(),
        teambased_pong_basic(),
        teambased_pong_crowd(),
        unscrambled_basic(),
    };
    return scenarios;
}

const Scenario* find_scenario(const std::string& name) {
    for (const Scenario& scenario : all_scenarios()) {
        if (scenario.name == name) return &scenario;
    }
    return nullptr;
}
