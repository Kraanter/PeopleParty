#include "scenario_director.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

#include "../game.h"
#include "../minigames/minigame_registry.h"
#include "../party.h"
#include "../partyprep/partyprep.h"
#include "../util/globals.h"
#include "../util/random.h"

namespace {

constexpr std::uint64_t FNV_OFFSET = 14695981039346656037ull;
constexpr std::uint64_t FNV_PRIME = 1099511628211ull;

// This thread's CPU time. A tick timed by the wall clock also counts the time the OS ran something
// else in the middle of it, which on a loaded machine is tens of ms for a tick of under 1 ms.
double thread_cpu_ms() {
#ifdef CLOCK_THREAD_CPUTIME_ID
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0) return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
#endif
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::uint64_t fnv1a(std::uint64_t hash, const std::string& bytes) {
    for (unsigned char c : bytes) {
        hash ^= c;
        hash *= FNV_PRIME;
    }
    return hash;
}

}  // namespace

ScenarioDirector::ScenarioDirector(Game* game, const Scenario& scenario, bool record)
    : game(game), scenario_(scenario), recording(record) {
    pin_settings();
}

void ScenarioDirector::start() {
    // The lobby already sent the host its opening frames, before this director existed: send them
    // again, with the pinned settings, so a recording opens as a real host connect does
    if (auto prep = dynamic_cast<PartyPrep*>(game->current_state())) {
        prep->start();
    }

    // In order, one after another: client ids rise in scenario order, and every Client*-keyed
    // map (ClientIdLess) iterates the bots in that order. Each joins like a phone: the name the
    // browser encodes into the join URL, and a lobby update for everyone.
    for (const std::string& name : scenario_.players) {
        Client* bot = client_repository.CreateClient(browser_path_encode(name), game->party);
        bot->scripted = true;
        bots.push_back(bot);
    }
    std::cout << "scenario " << scenario_.name << " attached to party " << game->party->party_id << std::endl;
}

std::string ScenarioDirector::plain_name(const Client* client) const {
    for (size_t i = 0; i < bots.size(); i++) {
        if (bots[i] == client) return scenario_.players[i];
    }
    return client->name;
}

void ScenarioDirector::pin_settings() {
    PartySettings* settings = game->party->settings;
    bool listed = false;
    for (MiniGameSettings& setting : settings->minigames) {
        setting.enabled = scenario_.game == setting.registration->key;
        listed = listed || setting.enabled;
    }
    // A local_only minigame (unscrambled) is played anyway, outside localhost too
    if (!listed) {
        if (const MiniGameRegistration* registration = find_minigame(scenario_.game)) {
            settings->minigames.push_back({registration});
        }
    }
    settings->SetNumberOfRounds(1);
}

void ScenarioDirector::on_queue_fill() {
    // The host may have changed the settings in the lobby
    pin_settings();
}

void ScenarioDirector::before_minigame() {
    // Minigames draw randomness in their constructors, which run right after this
    pp::seed(scenario_.seed);

    playing = true;
    anchors.clear();
    sent.assign(scenario_.inputs.size(), false);
    placements_.clear();
    problems_.clear();
    trace_.clear();
    digest = FNV_OFFSET;
    result_ready = false;
    input_times_.clear();
}

std::string ScenarioDirector::describe(int input) const {
    const ScenarioInput& in = scenario_.inputs[input];
    std::ostringstream text;
    text << "input " << input << " (" << scenario_.players[in.player] << ", "
         << (in.round == 0 ? std::string("PLAYING") : "round " + std::to_string(in.round)) << " +" << in.at << ")";
    return text.str();
}

void ScenarioDirector::before_tick(GameState* state, int dt) {
    auto minigame = dynamic_cast<MiniGame*>(state);
    if (playing && minigame != nullptr) {
        // The inputs due by the end of this tick, in time order (declaration order on a tie)
        std::vector<std::pair<std::int64_t, int>> due;
        for (int i = 0; i < (int)scenario_.inputs.size(); i++) {
            const ScenarioInput& input = scenario_.inputs[i];
            auto anchor = anchors.find(input.round);
            if (sent[i] || anchor == anchors.end()) continue;
            std::int64_t at = anchor->second + input.at;
            if (at <= now + dt) due.emplace_back(at, i);
        }
        std::sort(due.begin(), due.end());

        for (auto [at, i] : due) {
            sent[i] = true;
            if (minigame->stage() != MiniGameStage::PLAYING) {
                problems_.push_back(describe(i) + " fell due in " + stage_name(minigame->stage()));
                continue;
            }

            const ScenarioInput& input = scenario_.inputs[i];
            Client* bot = bots[input.player];
            ScenarioContext ctx{*minigame, *bot};
            clock = std::max(at, now);
            if (recording) input_times_[bot->client_id].emplace_back(clock, minigame->round_number());
            int times = input.times ? input.times(ctx) : 1;
            for (int n = 0; n < times; n++) {
                // Finished in the builder's own (aligned) buffer and read in place, like a socket frame
                flatbuffers::FlatBufferBuilder builder;
                auto payload = input.build(builder, ctx);
                builder.Finish(CreateMessage(builder, MessageType_MiniGame, Payload_MiniGamePayloadType, payload.Union()));
                game->deliver_input(GetMessage(builder.GetBufferPointer()), bot);
            }

            std::ostringstream line;
            line << describe(i) << " at " << at << (times != 1 ? " x" + std::to_string(times) : "");
            trace_.push_back(line.str());
            // An input can't finish the state today; if one ever does, Game applies it now
            if (game->current_state() != state) break;
        }
    }

    now += dt;
    clock = now;
    // The tick itself runs right after this returns (Game::advance)
    tick_started_ms = thread_cpu_ms();
}

void ScenarioDirector::after_tick(GameState* state) {
    auto minigame = dynamic_cast<MiniGame*>(state);

    // CPU time of the countdown tick and the state's tick, against the state's own interval
    double ms = thread_cpu_ms() - tick_started_ms;
    if (state->tick_interval > 0 &&
        (slowest_tick_.interval == 0 || ms / state->tick_interval > slowest_tick_.ms / slowest_tick_.interval)) {
        std::string screen = minigame != nullptr ? std::string("MiniGame ") + stage_name(minigame->stage())
                                                 : dynamic_cast<Leaderboard*>(state) != nullptr ? "Leaderboard" : "?";
        if (minigame != nullptr && minigame->round_stage_name() != nullptr) {
            screen += std::string(" ") + minigame->round_stage_name() + " r" + std::to_string(minigame->round_number());
        }
        slowest_tick_ = {ms, state->tick_interval, screen};
    }

    if (!playing || minigame == nullptr || minigame->stage() == MiniGameStage::INTRODUCTION) return;

    // PLAYING began on this tick (on_start ran in it), and so did round 1 for round games
    anchors.try_emplace(0, now);
    int round = minigame->round_number();
    if (round > 0) anchors.try_emplace(round, now);
}

void ScenarioDirector::on_result(const std::vector<std::pair<Client*, int>>& placements) {
    if (!playing) return;
    playing = false;

    for (const auto& [client, placement] : placements) {
        placements_.emplace_back(plain_name(client), placement);
    }
    for (int i = 0; i < (int)scenario_.inputs.size(); i++) {
        if (!sent[i]) problems_.push_back(describe(i) + " was never sent");
    }
    result_ready = true;

    std::ostringstream line;
    line << "scenario " << scenario_.name << ":";
    for (const auto& [name, placement] : placements_) line << " " << name << " " << placement;
    line << ", frames 0x" << std::hex << std::setw(16) << std::setfill('0') << digest << std::dec;
    if (!problems_.empty()) line << ", " << problems_.size() << " problem(s)";
    std::cout << line.str() << std::endl;
    for (const std::string& problem : problems_) std::cout << "  " << problem << std::endl;
}

void ScenarioDirector::on_sent(const Client* to, const std::string& message) {
    if (!playing) return;
    digest = fnv1a(digest, to->name);
    digest = fnv1a(digest, std::string(1, '\0'));
    digest = fnv1a(digest, message);
}

void ScenarioDirector::on_frame(const Client* to, const std::string& message) {
    if (!recording) return;
    recorder_.record(to, message, clock, game->current_state());
}

bool ScenarioDirector::write_fixture(const std::string& path) const {
    if (!recording) return false;

    FixtureInfo info;
    info.scenario = scenario_.name;
    info.game = scenario_.game;
    // The name's suffix: <game>_basic or <game>_crowd (checked by scenario-test)
    size_t underscore = scenario_.name.rfind('_');
    info.fixture = underscore == std::string::npos ? scenario_.name : scenario_.name.substr(underscore + 1);
    const MiniGameRegistration* registration = find_minigame(scenario_.game);
    info.local_only = registration != nullptr && registration->local_only;
    info.seed = scenario_.seed;
    info.party_id = game->party->party_id;
    info.placements = placements_;
    for (size_t i = 0; i < bots.size(); i++) {
        FixtureInfo::Player player{.typed = scenario_.players[i], .roster_index = (int)i};
        auto inputs = input_times_.find(bots[i]->client_id);
        if (inputs != input_times_.end()) player.inputs = inputs->second;
        for (const auto& [name, placement] : placements_) {
            if (name == scenario_.players[i]) player.placement = placement;
        }
        info.players[bots[i]->client_id] = player;
    }
    return recorder_.write_json(path, info);
}
