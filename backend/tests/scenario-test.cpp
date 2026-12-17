#include <doctest/doctest.h>

#include <algorithm>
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
#include "../src/util/random.h"

// The headless scenario runner (Phase 2c): every scenario in src/dev/scenarios is played twice on
// virtual time, start to the leaderboard, and checked against its expected placements and against
// its own replay. PP_SCENARIO_PRINT=1 prints each scenario's placements (paste-ready), input trace
// and playability stats, for writing a new scenario: ./build/Tests -tc=Scenarios -sc=<name>
//
// Every run records the frames each client receives (FrameRecorder). PP_SCENARIO_RECORD=<dir>
// writes the first run of each scenario to <dir>/<scenario>.json, the fixtures the frontend visual
// suite replays (docs/test-infrastructure-plan.md, T1/T2). They come from the current build and are
// never committed: GameStateType values depend on the schema build order.

namespace {

// How long a run keeps going once the leaderboard is up, so a fixture has a few podium frames
constexpr int LEADERBOARD_RECORD_TIME = 3 SECONDS;

// Playability budgets (docs/ui-requirements.md §7, set by the owner from the T1 measurements): per
// recipient, the largest frame and the most bytes in any 1 s of the game and the leaderboard
constexpr int HOST_LARGEST_FRAME = 8000;
constexpr int HOST_PEAK_PER_SECOND = 48000;
constexpr int PLAYER_LARGEST_FRAME = 2000;
constexpr int PLAYER_PEAK_PER_SECOND = 8000;
// Known to go over the player peak: each is an open bug in docs/known-bugs.md and an exception in the
// spec §7
const std::set<std::string> PLAYER_PEAK_EXCEPTIONS = {
    "teambased_pong",  // its known-bugs entry: the team prep sends both rosters to every phone every 33 ms
};

struct ScenarioRun {
    bool reached_leaderboard = false;
    std::vector<std::pair<std::string, int>> placements;
    std::vector<std::string> problems;
    std::vector<std::string> trace;
    std::uint64_t digest = 0;
    std::vector<RecipientStats> stats;
    std::int64_t party_peak_per_second = 0;
    ScenarioDirector::TickTiming slowest_tick;
    bool fixture_written = false;
};

// Plays the scenario once. With `record`, it also collects the playability stats, and a non-empty
// `fixture_path` writes the recording there.
ScenarioRun run_scenario(const Scenario& scenario, bool record = false, const std::string& fixture_path = "") {
    ScenarioRun run;
    // Pins the room code (generate_party_id draws from pp::random), so a fixture's lobby screen is the
    // same on every recording. The director seeds again right before the minigame is built.
    pp::seed(scenario.seed);
    TestParty test(0, scenario.game, 1);
    test.game()->attach_scenario(scenario, record);
    test.send(test.host, TestParty::start_game_message());

    run.reached_leaderboard = test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 15 MINUTES);
    if (run.reached_leaderboard) test.run_for(LEADERBOARD_RECORD_TIME);

    const ScenarioDirector* director = test.game()->scenario();
    if (director->has_result()) {
        run.placements = director->placements();
        run.problems = director->problems();
        run.trace = director->trace();
        run.digest = director->frame_digest();
    }
    run.slowest_tick = director->slowest_tick();
    if (record) {
        run.stats = director->recorder()->stats();
        run.party_peak_per_second = director->recorder()->party_peak_per_second();
        if (!fixture_path.empty()) run.fixture_written = director->write_fixture(fixture_path);
    }
    return run;
}

// PP_SCENARIO_RECORD: the folder fixtures are written to, or empty
std::string record_dir() {
    const char* value = std::getenv("PP_SCENARIO_RECORD");
    return value != nullptr ? std::string(value) : std::string();
}

// The host, the player with the most bytes in a second, the party, and the slowest tick
void print_stats(const ScenarioRun& run) {
    const RecipientStats* host = nullptr;
    const RecipientStats* worst = nullptr;
    for (const RecipientStats& stats : run.stats) {
        if (stats.host) {
            host = &stats;
        } else if (worst == nullptr || stats.peak_per_second > worst->peak_per_second) {
            worst = &stats;
        }
    }
    auto line = [](const char* role, const RecipientStats& stats) {
        std::cout << "  " << role << " " << stats.name << ": " << stats.frames << " frames, largest " << stats.largest_frame
                  << " B, peak " << stats.peak_per_second << " B/s, mean " << (std::int64_t)stats.mean_per_second
                  << " B/s in the minigame" << std::endl;
    };
    if (host != nullptr) line("host", *host);
    if (worst != nullptr) line("worst player", *worst);
    std::cout << "  party peak " << run.party_peak_per_second << " B/s; slowest tick " << std::fixed << std::setprecision(2)
              << run.slowest_tick.ms << " ms of " << run.slowest_tick.interval << " (" << run.slowest_tick.screen << ")"
              << std::defaultfloat << std::endl;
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
            const std::string dir = record_dir();
            ScenarioRun first = run_scenario(scenario, true, dir.empty() ? "" : dir + "/" + scenario.name + ".json");
            ScenarioRun second = run_scenario(scenario);
            if (!dir.empty()) CHECK_MESSAGE(first.fixture_written, "could not write " << dir << "/" << scenario.name << ".json");
            // Both parties ended: nothing left ticking, every state freed
            CHECK_EQ(GameState::live_count(), live_before);
            CHECK_EQ(GameLoop::timer_count(), 0);

            if (print_mode()) {
                std::cout << scenario.name << ": " << initializer(first.placements) << ", frames 0x" << std::hex
                          << std::setw(16) << std::setfill('0') << first.digest << std::dec << std::endl;
                for (const std::string& line : first.trace) std::cout << "  " << line << std::endl;
                for (const std::string& line : first.problems) std::cout << "  PROBLEM " << line << std::endl;
                print_stats(first);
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

            // Playability: what each client receives stays within the budgets
            for (const RecipientStats& stats : first.stats) {
                CAPTURE(stats.name);
                if (stats.host) {
                    CHECK(stats.largest_frame <= HOST_LARGEST_FRAME);
                    CHECK(stats.peak_per_second <= HOST_PEAK_PER_SECOND);
                } else {
                    CHECK(stats.largest_frame <= PLAYER_LARGEST_FRAME);
                    if (PLAYER_PEAK_EXCEPTIONS.count(scenario.game) == 0) CHECK(stats.peak_per_second <= PLAYER_PEAK_PER_SECOND);
                }
            }
#ifndef PP_SANITIZED
            // A tick slower than its own interval can't keep real time. Timed in the thread's CPU time,
            // so a loaded machine doesn't fail it; not on the much slower sanitizer builds
            CHECK_MESSAGE(first.slowest_tick.ms < first.slowest_tick.interval,
                          "slowest tick " << first.slowest_tick.ms << " ms of " << first.slowest_tick.interval << " ("
                                          << first.slowest_tick.screen << ")");
#endif
        }
    }
}

// A finished minigame (its registry entry has no local_only) has two scenarios: <key>_basic (4
// players) and <key>_crowd (the crowd roster, docs/ui-requirements.md §2). A game still being built
// needs none: its tests are written once it's finished. A scenario for an unregistered game would
// play nothing (Start is ignored when no minigame is enabled).
TEST_CASE("Every finished minigame has a basic and a crowd scenario, and every scenario a registered minigame") {
    for (const Scenario& scenario : all_scenarios()) {
        const MiniGameRegistration* registration = find_minigame(scenario.game);
        CHECK_MESSAGE(registration != nullptr, "scenario " << scenario.name << " plays unregistered minigame " << scenario.game);
        // The visual suite reads the fixture kind from the name
        CHECK_MESSAGE((scenario.name == scenario.game + "_basic" || scenario.name == scenario.game + "_crowd"),
                      "scenario " << scenario.name << " is not named " << scenario.game << "_basic or _crowd");
        if (registration != nullptr && scenario.name == scenario.game + "_crowd") {
            int size = registration->max_players == -1 ? 16 : std::min(16, registration->max_players);
            CHECK_MESSAGE(scenario.players == crowd_players(size),
                          "scenario " << scenario.name << " must play crowd_players(" << size << ")");
        }
    }
    for (const MiniGameRegistration& registration : minigame_registry()) {
        if (registration.local_only) continue;
        for (const std::string& name : {std::string(registration.key) + "_basic", std::string(registration.key) + "_crowd"}) {
            CHECK_MESSAGE(find_scenario(name) != nullptr,
                          "finished minigame " << std::string(registration.key) << " has no " << name << " scenario in src/dev/scenarios/");
        }
    }
}

// The crowd roster is stored the way a phone's join stores it: percent-encoded by the browser
TEST_CASE("Crowd roster and name encoding") {
    CHECK_EQ(browser_path_encode("Zoë 🎉"), "Zo%C3%AB%20%F0%9F%8E%89");  // the spec's example
    CHECK_EQ(browser_path_encode("O'Brien"), "O'Brien");
    CHECK_EQ(browser_path_encode("Maximilian Jr. 3"), "Maximilian%20Jr.%203");
    CHECK_EQ(browser_path_encode("Ann"), "Ann");

    // Within the name policy: 1–16 code points, unique, none of / \ ? # %
    const std::vector<std::string>& roster = crowd_roster();
    CHECK_EQ(roster.size(), 16);
    CHECK_EQ(std::set<std::string>(roster.begin(), roster.end()).size(), roster.size());
    for (const std::string& name : roster) {
        CAPTURE(name);
        int code_points = 0;
        for (unsigned char c : name) code_points += (c & 0xC0) != 0x80;
        CHECK(code_points >= 1);
        CHECK(code_points <= 16);
        CHECK(name.find_first_of("/\\?#%") == std::string::npos);
    }
    CHECK_EQ(crowd_players(12).size(), 12);
    CHECK_EQ(crowd_players(12).front(), roster.front());
}

// What a fixture holds: every client's frames from its ack on, in time order, through the lobby,
// the minigame and the leaderboard
TEST_CASE("Frame recorder") {
    const Scenario* scenario = find_scenario("shell_shuffle_basic");
    REQUIRE(scenario != nullptr);
    TestParty test(0, scenario->game, 1);
    test.game()->attach_scenario(*scenario, true);
    test.send(test.host, TestParty::start_game_message());
    REQUIRE(test.run_until([&] { return state_is<Leaderboard>(test.state()); }, 15 MINUTES));

    const FrameRecorder* recorder = test.game()->scenario()->recorder();
    REQUIRE(recorder != nullptr);
    CHECK_EQ(recorder->camel_name(), "shellShuffle");
    CHECK_EQ(recorder->recipients().size(), scenario->players.size() + 1);

    for (const auto& [id, recipient] : recorder->recipients()) {
        CAPTURE(recipient.name);
        REQUIRE_FALSE(recipient.frames.empty());
        CHECK_EQ(recorder->screens()[recipient.frames.front().screen].type, recipient.host ? "Host" : "Join");

        std::set<std::string> seen;
        std::int64_t last = 0;
        for (const RecordedFrame& frame : recipient.frames) {
            CHECK(frame.t >= last);
            last = frame.t;
            const FrameScreen& screen = recorder->screens()[frame.screen];
            seen.insert(screen.type);
            if (screen.round_stage == "ROUND_RESULT") seen.insert("ROUND_RESULT");
        }
        CHECK(seen.count("PartyPrep") == 1);
        CHECK(seen.count("MiniGame") == 1);
        CHECK(seen.count("Leaderboard") == 1);
        // The round result goes to the host only in this game
        if (recipient.host) CHECK(seen.count("ROUND_RESULT") == 1);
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
