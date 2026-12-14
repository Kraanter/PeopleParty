#include <doctest/doctest.h>

#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "test-party.h"
#include "../src/dev/scenario_director.h"
#include "../src/dev/scenarios/scenarios.h"

// The headless scenario runner (Phase 2c): every scenario in src/dev/scenarios is played twice on
// virtual time, start to the leaderboard, and checked against its expected placements and against
// its own replay. PP_SCENARIO_PRINT=1 prints each scenario's placements (paste-ready) and input
// trace, for writing a new scenario: ./build/Tests -tc=Scenarios -sc=<name>

namespace {

struct ScenarioRun {
    bool reached_leaderboard = false;
    std::vector<std::pair<std::string, int>> placements;
    std::vector<std::string> problems;
    std::vector<std::string> trace;
    std::uint64_t digest = 0;
};

ScenarioRun run_scenario(const Scenario& scenario) {
    ScenarioRun run;
    TestParty test(0, scenario.game, 1);
    test.game()->attach_scenario(scenario);
    test.send(test.host, TestParty::start_game_message());

    run.reached_leaderboard = test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 15 MINUTES);
    const ScenarioDirector* director = test.game()->scenario();
    if (director->has_result()) {
        run.placements = director->placements();
        run.problems = director->problems();
        run.trace = director->trace();
        run.digest = director->frame_digest();
    }
    return run;
}

// {{"Ann", 1}, {"Bob", 2}}, ready to paste into a Scenario
std::string initializer(const std::vector<std::pair<std::string, int>>& placements) {
    std::ostringstream text;
    text << "{";
    for (size_t i = 0; i < placements.size(); i++) {
        text << (i ? ", " : "") << "{\"" << placements[i].first << "\", " << placements[i].second << "}";
    }
    text << "}";
    return text.str();
}

// Placements compare by name: tied players may come back in either order
std::map<std::string, int> by_name(const std::vector<std::pair<std::string, int>>& placements) {
    return {placements.begin(), placements.end()};
}

bool print_mode() {
    const char* value = std::getenv("PP_SCENARIO_PRINT");
    return value != nullptr && *value != '\0' && std::string(value) != "0";
}

}  // namespace

TEST_CASE("Scenarios") {
    for (const Scenario& scenario : all_scenarios()) {
        SUBCASE(scenario.name.c_str()) {
            const int live_before = GameState::live_count();
            ScenarioRun first = run_scenario(scenario);
            ScenarioRun second = run_scenario(scenario);
            // Both parties ended: nothing left ticking, every state freed
            CHECK_EQ(GameState::live_count(), live_before);
            CHECK_EQ(GameLoop::timer_count(), 0);

            if (print_mode()) {
                std::cout << scenario.name << ": " << initializer(first.placements) << ", frames 0x" << std::hex
                          << std::setw(16) << std::setfill('0') << first.digest << std::dec << std::endl;
                for (const std::string& line : first.trace) std::cout << "  " << line << std::endl;
                for (const std::string& line : first.problems) std::cout << "  PROBLEM " << line << std::endl;
            }

            REQUIRE(first.reached_leaderboard);

            // Every bot is placed exactly once, within 1..n
            std::set<std::string> names;
            for (const auto& [name, placement] : first.placements) {
                CHECK(placement >= 1);
                CHECK(placement <= (int)scenario.players.size());
                names.insert(name);
            }
            CHECK_EQ(first.placements.size(), scenario.players.size());
            CHECK_EQ(names, std::set<std::string>(scenario.players.begin(), scenario.players.end()));

            // A physics game may take another path off the platform it was recorded on
            if (!scenario.physics || SCENARIO_RECORDING_PLATFORM) {
                std::string problems;
                for (const std::string& problem : first.problems) problems += "\n  " + problem;
                CHECK_MESSAGE(first.problems.empty(), "input problems:" << problems);
                CHECK_MESSAGE(by_name(first.placements) == by_name(scenario.expected_placements),
                              "expected " << initializer(scenario.expected_placements) << "\n  actual "
                                          << initializer(first.placements));
            }

            // The same scenario replays the identical game: same placements, same frames
            CHECK(by_name(second.placements) == by_name(first.placements));
            CHECK_EQ(second.digest, first.digest);
        }
    }
}

// CLAUDE.md: "a new minigame gets a scenario too". A scenario for an unregistered game would play
// nothing (Start is ignored when no minigame is enabled).
TEST_CASE("Every registered minigame has a scenario, and every scenario a registered minigame") {
    std::set<std::string> scenario_games;
    for (const Scenario& scenario : all_scenarios()) {
        CHECK_MESSAGE(find_minigame(scenario.game) != nullptr,
                      "scenario " << scenario.name << " plays unregistered minigame " << scenario.game);
        scenario_games.insert(scenario.game);
    }
    for (const MiniGameRegistration& registration : minigame_registry()) {
        CHECK_MESSAGE(scenario_games.count(registration.key) == 1,
                      "minigame " << std::string(registration.key) << " has no scenario in src/dev/scenarios/");
    }
}

// A scenario whose script holds for every seed (Scenario::any_seed) keeps its placements under other
// seeds too. Its inputs read the answers from the running game, so this checks the game logic, not
// one lucky draw (Phase 3's round conversions must keep the order of the random draws only for the
// recorded scenarios).
TEST_CASE("Scenarios under other seeds") {
    for (const Scenario& scenario : all_scenarios()) {
        if (!scenario.any_seed) continue;
        SUBCASE(scenario.name.c_str()) {
            for (std::uint32_t seed : {1u, 7u, 42u, 1234u, 99991u}) {
                Scenario reseeded = scenario;
                reseeded.seed = seed;
                ScenarioRun run = run_scenario(reseeded);
                REQUIRE(run.reached_leaderboard);
                std::string problems;
                for (const std::string& problem : run.problems) problems += "\n  " + problem;
                CHECK_MESSAGE(run.problems.empty(), "seed " << seed << ", input problems:" << problems);
                CHECK_MESSAGE(by_name(run.placements) == by_name(scenario.expected_placements),
                              "seed " << seed << ": expected " << initializer(scenario.expected_placements)
                                      << "\n  actual " << initializer(run.placements));
            }
        }
    }
}
