//
// Created by itssiem on 5/15/24.
//

#include "game.h"
#include "util/flatbuffer/flatbuffer_message_builder.h"
#include "util/game_loop.h"

Game::Game(Party* party) {
    this->party = party;

    MiniGame* minigame;

    current_gamestate = new PartyPrep(this);
}

void Game::add_minigames() {
    std::vector<MiniGame *> temp_minigames;

    if (party->settings->IsMiniGameEnabled("crazy_counting")) { temp_minigames.push_back(new CrazyCounting_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("memory_mixer")) { temp_minigames.push_back(new MemoryMixer_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("business_bailout")) { temp_minigames.push_back(new BusinessBailout_Minigame(this)); }
    if (party->settings->IsMiniGameEnabled("rps_bracket")) { temp_minigames.push_back(new RPSBracket_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("launch_party")) { temp_minigames.push_back(new LaunchParty_Minigame(this)); }
    if (party->settings->IsMiniGameEnabled("right_on_time")) { temp_minigames.push_back(new RightOnTime_Minigame(this)); }
    if (party->settings->IsMiniGameEnabled("highway_hustle")) { temp_minigames.push_back(new HighwayHustle_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("marble_mania")) { temp_minigames.push_back(new MarbleMania_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("unscrambled")) { temp_minigames.push_back(new Unscrambled_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("teambased_pong")) { temp_minigames.push_back(new TeambasedPong_MiniGame(this)); }
    if (party->settings->IsMiniGameEnabled("shell_shuffle")) { temp_minigames.push_back(new ShellShuffle_MiniGame(this)); }
    // add a rule in frontend/src/components/partyManagment/minigamePlayerBounds.ts
    // ONLY IF minigame min/max is different than 1/-1 players (-1 = no limit)

    auto rd = std::random_device{};
    auto rng = std::default_random_engine{rd()};
    std::shuffle(std::begin(temp_minigames), std::end(temp_minigames), rng);

    if (last_minigame == temp_minigames.front()->get_camel_case_name())
    {
        std::reverse(temp_minigames.begin(), temp_minigames.end());
    }

    for (auto minigame : temp_minigames)
    {
        miniGames.push(minigame);
    }
}

Game::~Game() {
    delete current_gamestate;
    while (!miniGames.empty()) {
        delete miniGames.front();
        miniGames.pop();
    }
    current_gamestate = nullptr;
}

void Game::process_input(const Message* payload, Client* from) {
    assert_loop_thread();
    if (current_gamestate != nullptr) {
        current_gamestate->process_input(payload, from);
    }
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
}

void Game::client_resumed(Client* client) {
    if (current_gamestate == nullptr) return;

    // Always tell a resumed client the real pause state, so a stale "paused" overlay clears
    client->send(FlatbufferMessageBuilder::buildPauseMessage(current_gamestate->paused));
    current_gamestate->client_resumed(client);
}

void Game::host_disconnected() {
    // Nobody can see the game without the host screen: freeze it. The host resumes it with the
    // existing Pause/Resume control once reconnected.
    if (current_gamestate != nullptr) {
        current_gamestate->set_paused(true);
    }
}

int score(int place, int max_score, int players) {
    if (players == 1) return max_score;
    return (max_score / (players - 1)) * (players - place);
}

bool cmp(std::pair<const Client*, std::pair<int, int>>& a, std::pair<const Client*, std::pair<int, int>>& b) { 
    return a.second.first > b.second.first; 
} 

void sort(std::map<const Client*, std::pair<int, int>>& M) { 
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
    // A minigame may still hold pointers to players that were removed mid-game; never score those
    // (it would re-insert a ghost entry keyed by a dangling pointer)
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

void Game::handle_new_minigame() {
    // If last minigame, go to party prep
    if (party->settings->game_finished == true ||
        last_minigame != "" && party->settings->number_of_rounds != 0 && party->settings->current_round >= party->settings->number_of_rounds)
    {
        // reset the game
        party->settings->game_finished = false;
        party->settings->current_round = 0;
        
        while (miniGames.size() > 0)
        {
            delete miniGames.front();
            miniGames.pop();
        }

        // clear leaderboards
        leaderboard.clear();
        previous_leaderboard.clear();

        current_gamestate = new PartyPrep(this);

        current_gamestate->update(0);

        return;
    }
    // start next minigame
    else
    {
        if (miniGames.size() < 1)
        {
            add_minigames();
        }

        // check if the minigame meets the min/max players requirements
        while (true)
        {
            // check the first minigame in the queue
            MiniGame* mg = miniGames.front();

            // get player count (exclude host and spectators)
            auto clients = get_clients();
            int player_count = 0;
            for (auto client : clients) {
                if (!client->isHost) {
                    player_count++;
                }
            }

            //int player_count = get_clients()..size();
            if ((mg->min_players != -1 && player_count < mg->min_players) || (mg->max_players != -1 && player_count > mg->max_players))
            {
                // does not meet requirements, remove from queue and delete
                miniGames.pop();
                delete mg;
                party->settings->number_of_rounds++;

                // if no more minigames, go to leaderboard
                if (miniGames.size() < 1)
                {
                    party->settings->game_finished = true;
                    current_gamestate = new Leaderboard(this);
                    ((Leaderboard *)current_gamestate)->start();
                    return;
                }
            }
            else
            {
                // meets requirements, break the loop and start the minigame
                break;
            }
        }

        current_gamestate = (GameState *)miniGames.front();
        miniGames.pop();
        ((MiniGame *)current_gamestate)->start();
        last_minigame = ((MiniGame *)current_gamestate)->get_camel_case_name();
        party->settings->current_round++;
    }
}