#include "scenarios.h"

const std::vector<Scenario>& all_scenarios() {
    // Built on first use, not at static initialization
    static const std::vector<Scenario> scenarios = {
        business_bailout_basic(),
        crazy_counting_basic(),
        highway_hustle_basic(),
        launch_party_basic(),
        marble_mania_basic(),
        memory_mixer_basic(),
        right_on_time_basic(),
        rps_bracket_basic(),
        shell_shuffle_basic(),
        teambased_pong_basic(),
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
