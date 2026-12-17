//
// Created by itssiem on 5/15/24.
//

#include "game.h"
#include "minigames/minigame_registry.h"
#include "util/flatbuffer/flatbuffer_message_builder.h"
#include "util/game_loop.h"
#include "util/random.h"
#include "dev/scenario_director.h"

Game::Game(Party* party) {
    this->party = party;

    // Installed by start(), once party->game points here (the first sends stamp its timer)
    pending_state = new PartyPrep(this);
}

void Game::start() {
    apply_pending_transition();
}

void Game::add_minigames() {
    // A scenario pins the settings to its game first
    if (director != nullptr) director->on_queue_fill();

    // Every enabled minigame, by registry entry: each is constructed only when it's played
    std::vector<const MiniGameRegistration*> queued;
    for (const MiniGameSettings& setting : party->settings->minigames) {
        if (setting.enabled) queued.push_back(setting.registration);
    }

    pp::shuffle(queued.begin(), queued.end());

    // Never the same minigame twice in a row across a refill
    if (!queued.empty() && last_minigame == queued.front()->key)
    {
        std::reverse(queued.begin(), queued.end());
    }

    for (const MiniGameRegistration* registration : queued)
    {
        miniGames.push(registration);
    }
}

Game::~Game() {
    GameLoop::remove(ticker);
    ticker = 0;
    delete current_gamestate;
    delete pending_state;
    current_gamestate = nullptr;
    pending_state = nullptr;
    delete director;
    director = nullptr;
}

void Game::attach_scenario(const Scenario& scenario, bool record) {
    if (director != nullptr) return;
    director = new ScenarioDirector(this, scenario, record);
    // After the assignment: the bots' lobby frames reach the director through scenario()
    director->start();
}

void Game::process_input(const Message* payload, Client* from) {
    deliver_input(payload, from);
    apply_pending_transition();
}

void Game::deliver_input(const Message* payload, Client* from) {
    assert_loop_thread();
    if (current_gamestate == nullptr) return;
    if (payload->type() == MessageType_Pause) {
        // Every state pauses the same way (PartyPrep ignores it: the lobby isn't pausable)
        auto pause = payload->payload_as_PausePayloadType();
        if (pause != nullptr) current_gamestate->set_paused(pause->pause());
    } else {
        current_gamestate->process_input(payload, from);
    }
}

void Game::advance(int elapsed) {
    apply_pending_transition();
    GameState* state = current_gamestate;
    if (state == nullptr || state->paused || state->tick_interval <= 0) {
        accumulator = 0;
        return;
    }

    accumulator += elapsed;
    for (int steps = 0; accumulator >= state->tick_interval && steps < MAX_CATCHUP_STEPS; steps++) {
        if (director != nullptr) {
            // Bot input due by the end of this tick lands before it, as socket input would
            director->before_tick(state, state->tick_interval);
            if (pending_state != nullptr) {
                apply_pending_transition();
                return;
            }
        }
        state->countdown.tick(state->tick_interval);  // the time-left is exact, for every state
        state->tick(state->tick_interval);
        if (director != nullptr) director->after_tick(state);
        accumulator -= state->tick_interval;
        if (pending_state != nullptr) {
            // The state finished: the next one starts with an empty accumulator
            apply_pending_transition();
            return;
        }
        if (state->paused) {
            accumulator = 0;
            return;
        }
    }
    // Still behind after the catch-up cap: drop the backlog instead of ticking in a burst
    if (accumulator >= state->tick_interval) accumulator = 0;
}

void Game::state_finished(GameState* state) {
    // Only the current state can finish, and only once
    if (state != current_gamestate || pending_state != nullptr) return;

    if (auto minigame = dynamic_cast<MiniGame*>(state)) {
        if (party->settings->number_of_rounds != 0 && party->settings->current_round >= party->settings->number_of_rounds) {
            party->settings->game_finished = true;
        }
        // Called once: RPSBracket's result pops its bracket
        std::vector<std::pair<Client*, int>> result = minigame->getMinigameResult();
        last_result_.clear();
        for (const auto& [client, placement] : result) last_result_.emplace_back(client->client_id, placement);
        if (director != nullptr) director->on_result(result);
        update_leaderboard(result);
        pending_state = new Leaderboard(this);
    } else {
        // PartyPrep or Leaderboard
        pending_state = next_state();
    }
    refresh_ticker();
}

void Game::apply_pending_transition() {
    // A loop: a state may finish right in its start()
    while (pending_state != nullptr) {
        GameState* old_state = current_gamestate;
        current_gamestate = pending_state;
        pending_state = nullptr;
        delete old_state;

        accumulator = 0;
        current_gamestate->start();
        refresh_ticker();
    }
}

void Game::refresh_ticker() {
    bool wanted = pending_state != nullptr ||
                  (current_gamestate != nullptr && current_gamestate->tick_interval > 0 && !current_gamestate->paused);

    if (wanted && ticker == 0) {
        last_advance = GameLoop::wake_time();
        accumulator = 0;
        ticker = GameLoop::add([this]() { on_wake(); }, LOOP_RESOLUTION, LOOP_RESOLUTION);
    } else if (!wanted && ticker != 0) {
        GameLoop::remove(ticker);
        ticker = 0;
        accumulator = 0;
    }
}

void Game::on_wake() {
    auto now = GameLoop::wake_time();
    int elapsed = (int) std::chrono::duration_cast<std::chrono::milliseconds>(now - last_advance).count();
    last_advance = now;
    advance(elapsed);
    refresh_ticker();
}

std::int64_t Game::clock_ms() const {
    if (director != nullptr) return director->clock_ms();
    return std::chrono::duration_cast<std::chrono::milliseconds>(GameLoop::wake_time().time_since_epoch()).count();
}

int Game::getPartyId() {
    return party->party_id;
}

const std::vector<Client *> Game::get_clients() {
    return party->get_clients();
}

void Game::clients_changed(int client_id, bool joined) {
    if (current_gamestate != nullptr) {
        current_gamestate->clients_changed(client_id, joined);
    }

    Client* client = party->get_client(client_id);

    if (client == nullptr) {
        return;
    }

    if (joined) {
        leaderboard[client] = std::pair<int, int>(0, 1000);
        previous_leaderboard[client] = std::pair<int, int>(0, 0);
    } else {
        leaderboard.erase(client);
        previous_leaderboard.erase(client);
    }
    apply_pending_transition();
}

void Game::client_resumed(Client* client) {
    if (current_gamestate == nullptr) return;

    // Always tell a resumed client the real pause state, so a stale "paused" overlay clears
    client->send(FlatbufferMessageBuilder::buildPauseMessage(current_gamestate->paused));
    current_gamestate->client_resumed(client);
    apply_pending_transition();
}

void Game::host_disconnected() {
    // Nobody can see the game without the host screen: freeze it. The host resumes it with the
    // existing Pause/Resume control once reconnected.
    if (current_gamestate != nullptr) {
        current_gamestate->set_paused(true);
    }
    apply_pending_transition();
}

int score(int place, int max_score, int players) {
    if (players == 1) return max_score;
    return (max_score / (players - 1)) * (players - place);
}

bool cmp(std::pair<const Client*, std::pair<int, int>>& a, std::pair<const Client*, std::pair<int, int>>& b) { 
    return a.second.first > b.second.first; 
} 

void sort(std::map<const Client*, std::pair<int, int>, ClientIdLess>& M) { 
    std::vector<std::pair<const Client*, std::pair<int, int>>> A; 
    for (auto& it : M) { 
        A.push_back(it); 
    } 
    std::sort(A.begin(), A.end(), cmp);

    for (int i = 0; i < A.size(); i++) { 
        // if the score is the same as the previous player, they share the same placement
        if (i > 0 && A[i].second.first == A[i - 1].second.first) {
            M[A[i].first].second = M[A[i - 1].first].second;
        } else {
            M[A[i].first].second = i + 1; 
        }
    }
} 

void Game::update_leaderboard(std::vector<std::pair<Client *, int>> minigame_result) {
    // TODO: fix with new object
    previous_leaderboard = leaderboard;
    // A minigame may still rank players that were removed mid-game (their Client stays allocated
    // until the party ends); never score those, it would re-insert a ghost leaderboard entry
    std::vector<Client*> current_clients = get_clients();
    for (int i = 1; i <= minigame_result.size(); ++i) {
        Client* client = minigame_result[i - 1].first;
        if (std::find(current_clients.begin(), current_clients.end(), client) == current_clients.end()) {
            continue;
        }

        // get the count of other players that share the same placement
        int count = 0;
        for (int j = 0; j < minigame_result.size(); ++j) {
            if (minigame_result[j].second == minigame_result[i - 1].second) {
                count++;
            }
        }

        // calculate the score for the placement
        int cumulative_score = 0;
        for (int j = 0; j < count; ++j) {
            cumulative_score += score(minigame_result[i - 1].second + j, 1000, minigame_result.size());
        }

        leaderboard[client].first += cumulative_score / count;
    }
    sort(leaderboard);
}

GameState* Game::next_state() {
    // After the last round, back to the lobby
    if (party->settings->game_finished == true ||
        last_minigame != "" && party->settings->number_of_rounds != 0 && party->settings->current_round >= party->settings->number_of_rounds)
    {
        // reset the game
        party->settings->game_finished = false;
        party->settings->current_round = 0;

        miniGames = {};

        // clear leaderboards
        leaderboard.clear();
        previous_leaderboard.clear();

        return new PartyPrep(this);
    }

    if (miniGames.empty())
    {
        add_minigames();
    }

    // get player count (exclude host and spectators)
    int player_count = 0;
    for (auto client : get_clients()) {
        if (!client->isHost) {
            player_count++;
        }
    }

    // A minigame that doesn't fit the player count is dropped without being constructed. It isn't
    // a round: current_round only goes up for a minigame that is played.
    while (!miniGames.empty() && !miniGames.front()->fits(player_count))
    {
        miniGames.pop();
    }

    // Nothing left to play (every queued minigame was skipped, or none is enabled): the podium
    if (miniGames.empty())
    {
        party->settings->game_finished = true;
        return new Leaderboard(this);
    }

    const MiniGameRegistration* next = miniGames.front();
    miniGames.pop();
    last_minigame = next->key;
    party->settings->current_round++;
    // A scenario reseeds here: the constructor draws the minigame's randomness
    if (director != nullptr) director->before_minigame();
    return next->create(this);
}
