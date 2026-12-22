#include "teambased_pong_minigame.h"
#include "../../game.h"
#include "../../util/random.h"
#include <algorithm>

// ~30 fps physics and updates
TeambasedPong_MiniGame::TeambasedPong_MiniGame(Game* game) : RoundMiniGame(game, 33 MILLISECONDS) {
    result_duration = 6 SECONDS;

    // Rounds until at most one player is left. The sub-phases use the countdown; the match ends
    // the round itself (a score, or a tie at 60 s).
    elimination = true;
    end_round_when_all_submitted = false;
    end_round_on_timeout = false;
    round_result_duration = 3 SECONDS;
}

TeambasedPong_MiniGame::~TeambasedPong_MiniGame() {
    if (map) {
        delete map;
        map = nullptr;
    }
}

void TeambasedPong_MiniGame::on_round_start(int round) {
    // The first teams are drawn here; later ones when the previous round ends. A player removed
    // during the round result can leave a team empty: draw again.
    if (round == 1 || next_teamA_clients.empty() || next_teamB_clients.empty()) {
        prepare_next_round_teams();
    }

    remaining_round_time = round_prep_time;
    current_phase = PongPhase::ROUND_PREP;
    countdown.start(round_prep_time);

    // Use the pre-assigned next teams as current teams
    teamA_clients = next_teamA_clients;
    teamB_clients = next_teamB_clients;

    // Send round prep update to all clients
    send_round_prep_update([](Client*) { return true; });
}

std::vector<Client*> TeambasedPong_MiniGame::active_clients() const {
    std::vector<Client*> active;
    for (const auto& [id, player] : players) {
        if (!player.eliminated) active.push_back(player.client);
    }
    return active;
}

void TeambasedPong_MiniGame::prepare_next_round_teams() {
    next_teamA_clients.clear();
    next_teamB_clients.clear();

    // Shuffle active players
    std::vector<Client*> shuffled_players = active_clients();
    pp::shuffle(shuffled_players.begin(), shuffled_players.end());

    // Split into two teams
    std::size_t half = shuffled_players.size() / 2;
    for (std::size_t i = 0; i < shuffled_players.size(); i++) {
        Client* client = shuffled_players[i];
        TeambasedPong_Player* player = find_player(client);
        if (i < half) {
            next_teamA_clients.push_back(client);
            // Update player team enum immediately
            if (player != nullptr) player->team = Team::TEAM_A;
        } else {
            next_teamB_clients.push_back(client);
            // Update player team enum immediately
            if (player != nullptr) player->team = Team::TEAM_B;
        }
    }
}

void TeambasedPong_MiniGame::calculate_team_input() {
    // Calculate average input for each team
    float teamA_total = 0.0f;
    int teamA_count = 0;

    for (auto client : teamA_clients) {
        if (const TeambasedPong_Player* player = find_player(client)) {
            teamA_total += player->joystick_y;
            teamA_count++;
        }
    }

    float teamB_total = 0.0f;
    int teamB_count = 0;

    for (auto client : teamB_clients) {
        if (const TeambasedPong_Player* player = find_player(client)) {
            teamB_total += player->joystick_y;
            teamB_count++;
        }
    }

    // Apply average input to map
    if (map) {
        float teamA_input = teamA_count > 0 ? teamA_total / teamA_count : 0.0f;
        float teamB_input = teamB_count > 0 ? teamB_total / teamB_count : 0.0f;

        map->SetTeamInput(Team::TEAM_A, teamA_input);
        map->SetTeamInput(Team::TEAM_B, teamB_input);
    }
}

void TeambasedPong_MiniGame::on_round_tick(int delta_time) {
    switch (current_phase) {
        case PongPhase::ROUND_PREP:
            update_round_prep_phase(delta_time);
            break;
        case PongPhase::PLAYING:
            update_playing_phase(delta_time);
            break;
    }
}

void TeambasedPong_MiniGame::update_round_prep_phase(int delta_time) {
    // The views show the whole seconds left (rounded up): send only when that number changes. The
    // tick that ends the prep sends the play frames instead.
    auto shown_second = [](int ms) { return (ms + 999) / 1000; };
    const int shown_before = shown_second(remaining_round_time);
    remaining_round_time -= delta_time;
    if (remaining_round_time > 0 && shown_second(remaining_round_time) != shown_before) {
        send_round_prep_update([](Client*) { return true; });
    }

    if (remaining_round_time <= 0) {
        // Transition to PLAYING: create map and start physics
        if (map) {
            delete map;
        }
        map = new TeambasedPong_Map();
        map->Initialize();

        current_phase = PongPhase::PLAYING;
        remaining_round_time = round_time;
        countdown.start(round_time);

        send_host_update();
        for (Client* client : MiniGame::players()) {
            send_player_update(client);
        }
    }
}

void TeambasedPong_MiniGame::update_playing_phase(int delta_time) {
    if (!map) return;

    // Update remaining time
    remaining_round_time -= delta_time;

    // Active gameplay - calculate input and update physics
    calculate_team_input();

    // Update physics
    float dt = delta_time / 1000.0f; // Convert to seconds
    map->Update(dt);

    // Check for scoring
    Team scoring_team = map->GetScoringTeam();
    if (scoring_team != Team::SPECTATOR) {
        last_round_winner = scoring_team;
        end_round();
        return;
    }

    // Check for timeout (tie)
    if (remaining_round_time <= 0) {
        // Tie - both teams eliminated equally
        last_round_winner = Team::SPECTATOR;
        end_round();
        return;
    }

    // Send updates to clients
    send_host_update();
    for (Client* client : MiniGame::players()) {
        send_player_update(client);
    }
}

void TeambasedPong_MiniGame::on_round_end(int round) {
    // Update player match counts
    std::vector<Client*> winners;
    std::vector<Client*> losers;

    if (last_round_winner == Team::TEAM_A) {
        winners = teamA_clients;
        losers = teamB_clients;
    } else if (last_round_winner == Team::TEAM_B) {
        winners = teamB_clients;
        losers = teamA_clients;
    } else {
        // Tie - both teams eliminated
        losers = active_clients();
    }

    // Increment winners' played_matches
    for (auto client : winners) {
        if (TeambasedPong_Player* player = find_player(client)) {
            player->played_matches++;
        }
    }

    // Losers become spectators and are out
    for (auto client : losers) {
        if (TeambasedPong_Player* player = find_player(client)) {
            player->team = Team::SPECTATOR;
            eliminate(*player);
        }
    }

    // Prepare teams for next round if game continues
    if (active_player_count() > 1) {
        prepare_next_round_teams();
    }
}

void TeambasedPong_MiniGame::clients_changed(int client_id, bool joined) {
    RoundMiniGame::clients_changed(client_id, joined);
    if (joined) return;

    // A removed Client stays allocated until the party ends, so reading its id is safe
    auto drop = [client_id](std::vector<Client*>& team) {
        std::erase_if(team, [client_id](Client* client) { return client->client_id == client_id; });
    };
    drop(teamA_clients);
    drop(teamB_clients);
    drop(next_teamA_clients);
    drop(next_teamB_clients);

    if (in_round_prep()) send_round_prep_update([](Client*) { return true; });
}

void TeambasedPong_MiniGame::client_resumed(Client* client) {
    RoundMiniGame::client_resumed(client);
    if (in_round_prep()) send_round_prep_update([client](Client* c) { return c == client; });
}

// current_phase is already ROUND_PREP during the introduction, so the stages are checked too
bool TeambasedPong_MiniGame::in_round_prep() const {
    return stage() == MiniGameStage::PLAYING && round_stage == RoundStage::PLAYING && current_phase == PongPhase::ROUND_PREP;
}

// More matches won = higher ranking (players with same matches get same placement)
bool TeambasedPong_MiniGame::ranks_before(const TeambasedPong_Player& a, const TeambasedPong_Player& b) const {
    return a.played_matches > b.played_matches;
}

void TeambasedPong_MiniGame::process_round_input(const MiniGamePayloadType* payload, Client* from) {
    if (!payload) return;

    // Only process input during PLAYING phase
    if (current_phase != PongPhase::PLAYING) return;

    TeambasedPong_Player* player = find_player(from);
    if (player == nullptr) return;

    // Handle joystick input
    switch(payload->gamestatetype()) {
        case GameStateType_JoystickData: {
            auto input = payload->gamestatepayload_as_JoystickDataPayload();

            if (input) {
                // Update player's joystick Y value (only Y axis needed for pong)
                // Invert Y axis to match expected controls
                player->joystick_y = -input->y_pos();
            }
            break;
        }
        case GameStateType_JoystickEvent: {
            auto input = payload->gamestatepayload_as_JoystickEventPayload();
            if (input) {
                // if there is a stop event, reset joystick Y value to 0
                if (input->event_type() == JoystickEventType_Stop) {
                    player->joystick_y = 0.0f;
                }
            }
            break;
        }
        default:
            break;
    }
}

void TeambasedPong_MiniGame::send_host_update() {
    if (!map) return;

    flatbuffers::FlatBufferBuilder builder;

    // Get ball position
    Vector2D ball_pos = map->GetBallPosition();

    // Get paddle positions
    Vector2D paddle_a_pos = map->GetPaddlePosition(Team::TEAM_A);
    Vector2D paddle_b_pos = map->GetPaddlePosition(Team::TEAM_B);

    // The joystick as 0..100 (50 = still)
    auto direction_of = [this](Client* client) {
        const TeambasedPong_Player* player = find_player(client);
        float joystick_y = player != nullptr ? player->joystick_y : 0.0f;
        return (joystick_y + 1.0f) / 2.0f * 100.0f;
    };

    // Build team A players
    std::vector<flatbuffers::Offset<FBTeamPlayer>> team_a_buffer;
    for (auto client : teamA_clients) {
        auto name = builder.CreateString(client->name);
        team_a_buffer.push_back(CreateFBTeamPlayer(builder, name, direction_of(client)));
    }
    auto team_a_vector = builder.CreateVector(team_a_buffer);

    // Build team B players
    std::vector<flatbuffers::Offset<FBTeamPlayer>> team_b_buffer;
    for (auto client : teamB_clients) {
        auto name = builder.CreateString(client->name);
        team_b_buffer.push_back(CreateFBTeamPlayer(builder, name, direction_of(client)));
    }
    auto team_b_vector = builder.CreateVector(team_b_buffer);

    // Create the host payload
    auto payload = CreateTeambasedPongHostPayload(
        builder,
        current_round,
        remaining_round_time,
        TeambasedPong_Map::MAP_WIDTH,
        TeambasedPong_Map::MAP_HEIGHT,
        ball_pos.x,
        ball_pos.y,
        paddle_a_pos.x,
        paddle_a_pos.y,
        paddle_b_pos.x,
        paddle_b_pos.y,
        TeambasedPong_Map::PADDLE_WIDTH,
        TeambasedPong_Map::PADDLE_HEIGHT,
        team_a_vector,
        team_b_vector
    );

    // Send to host only
    send([this](Client* client) { return client == host(); }, builder, payload);
}

void TeambasedPong_MiniGame::send_player_update(Client* client) {
    flatbuffers::FlatBufferBuilder builder;

    // Determine player's team and if they're still playing (a late joiner is a spectator)
    PongTeam player_team = PongTeam_SPECTATOR;
    bool is_still_playing = false;

    if (const TeambasedPong_Player* player = find_player(client)) {
        // Convert Team enum to PongTeam enum
        switch (player->team) {
            case Team::TEAM_A:
                player_team = PongTeam_TEAM_A;
                break;
            case Team::TEAM_B:
                player_team = PongTeam_TEAM_B;
                break;
            case Team::SPECTATOR:
                player_team = PongTeam_SPECTATOR;
                break;
        }

        is_still_playing = !player->eliminated;
    }

    // Create the player payload
    auto payload = CreateTeambasedPongPlayerPayload(
        builder,
        current_round,
        remaining_round_time,
        player_team,
        is_still_playing
    );

    // Send to this specific client
    send([client](Client* c) { return c == client; }, builder, payload);
}

void TeambasedPong_MiniGame::send_round_result() {
    flatbuffers::FlatBufferBuilder builder;

    std::vector<Client*> active = active_clients();

    // Determine round winner type
    PongRoundWinner round_winner;
    std::string winning_player_name = "";

    if (active.size() == 1) {
        // Single winner - game over
        round_winner = PongRoundWinner_SINGLE_WINNER;
        winning_player_name = active[0]->name;
    } else if (last_round_winner == Team::TEAM_A) {
        round_winner = PongRoundWinner_TEAM_A_WON;
    } else if (last_round_winner == Team::TEAM_B) {
        round_winner = PongRoundWinner_TEAM_B_WON;
    } else {
        round_winner = PongRoundWinner_TIE;
    }

    // Build next team assignments
    std::vector<flatbuffers::Offset<FBNextTeamPlayer>> next_team_a_buffer;
    for (auto client : next_teamA_clients) {
        auto name = builder.CreateString(client->name);
        next_team_a_buffer.push_back(CreateFBNextTeamPlayer(builder, name));
    }
    auto next_team_a_vector = builder.CreateVector(next_team_a_buffer);

    std::vector<flatbuffers::Offset<FBNextTeamPlayer>> next_team_b_buffer;
    for (auto client : next_teamB_clients) {
        auto name = builder.CreateString(client->name);
        next_team_b_buffer.push_back(CreateFBNextTeamPlayer(builder, name));
    }
    auto next_team_b_vector = builder.CreateVector(next_team_b_buffer);

    // Create the round result payload
    auto winner_name = builder.CreateString(winning_player_name);
    bool has_next_round = active.size() > 1;

    auto payload = CreateTeambasedPongRoundResultPayload(
        builder,
        round_winner,
        winner_name,
        round_result_duration,
        has_next_round,
        next_team_a_vector,
        next_team_b_vector
    );

    // Send to all clients
    send([](Client*) { return true; }, builder, payload);
}

void TeambasedPong_MiniGame::send_results() {
    flatbuffers::FlatBufferBuilder builder;

    // Get the minigame results
    auto mini_game_result = getMinigameResult();

    // Build results vector
    std::vector<flatbuffers::Offset<FBTeambasedPongResultPair>> results_buffer;
    for (auto& [client, placement] : mini_game_result) {
        // Rounds won, from the player data
        const TeambasedPong_Player* player = find_player(client);
        int rounds_won = player != nullptr ? player->played_matches : 0;

        auto name = builder.CreateString(client->name);
        results_buffer.push_back(CreateFBTeambasedPongResultPair(builder, name, placement, rounds_won));
    }
    auto results_vector = builder.CreateVector(results_buffer);

    // Create the result payload
    auto payload = CreateTeambasedPongResultPayload(builder, results_vector);

    // Send to all clients
    send([](Client*) { return true; }, builder, payload);
}

void TeambasedPong_MiniGame::send_round_prep_update(const std::function<bool(Client*)>& filter) {
    flatbuffers::FlatBufferBuilder builder;

    // Build team A players
    std::vector<flatbuffers::Offset<FBRoundPrepPlayer>> team_a_buffer;
    for (auto client : teamA_clients) {
        auto name = builder.CreateString(client->name);
        team_a_buffer.push_back(CreateFBRoundPrepPlayer(builder, name));
    }
    auto team_a_vector = builder.CreateVector(team_a_buffer);

    // Build team B players
    std::vector<flatbuffers::Offset<FBRoundPrepPlayer>> team_b_buffer;
    for (auto client : teamB_clients) {
        auto name = builder.CreateString(client->name);
        team_b_buffer.push_back(CreateFBRoundPrepPlayer(builder, name));
    }
    auto team_b_vector = builder.CreateVector(team_b_buffer);

    auto payload = CreateTeambasedPongRoundPrepPayload(
        builder,
        current_round,
        remaining_round_time,
        team_a_vector,
        team_b_vector
    );

    send(filter, builder, payload);
}
