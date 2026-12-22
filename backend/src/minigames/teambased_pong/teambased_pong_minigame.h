#ifndef PEOPLEPARTY_BACKEND_TEAMBASED_PONG_MINIGAME_H
#define PEOPLEPARTY_BACKEND_TEAMBASED_PONG_MINIGAME_H

#include "../../flatbuffer/messageClass_generated.h"
#include "../round_minigame.h"
#include <functional>
#include <vector>
#include "teambased_pong_enums.h"
#include "teambased_pong_player.h"
#include "teambased_pong_map.h"

// Elimination in teams: each round shows the teams (ROUND_PREP), then one pong match (PLAYING,
// up to 60 s). The losing team is out, a tie knocks out everyone; the last player standing wins.
class TeambasedPong_MiniGame : public RoundMiniGame<TeambasedPong_Player> {
private:
    int round_prep_time = 5 SECONDS; // Time to show team assignments before round
    int round_time = 60 SECONDS; // Max time per round before tie

    // Game state
    PongPhase current_phase = PongPhase::ROUND_PREP;
    TeambasedPong_Map* map = nullptr;
    int remaining_round_time = 0; // ms left in ROUND_PREP or PLAYING (the payloads' time)

    // Track team assignments for current round
    std::vector<Client*> teamA_clients;
    std::vector<Client*> teamB_clients;

    // Track team assignments for NEXT round (shown during round result)
    std::vector<Client*> next_teamA_clients;
    std::vector<Client*> next_teamB_clients;

    // Track last round results
    Team last_round_winner = Team::SPECTATOR;

public:
    TeambasedPong_MiniGame(Game* game);
    ~TeambasedPong_MiniGame();

    // Also drops a removed player from the teams, and resends the team prep with them gone
    void clients_changed(int client_id, bool joined) override;
    // Also resends the team prep to a client that resumes during it
    void client_resumed(Client* client) override;

    std::string get_display_name() override { return "Team-Based Pong"; };
    std::string get_camel_case_name() override { return "teambasedPong"; };
    std::string get_description() override { return "Work together to control your paddle and defeat the other team!"; };

protected:
    void on_round_start(int round) override;
    void on_round_tick(int delta_time) override;
    void process_round_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_round_end(int round) override;
    void send_round_result() override; // Shows who won and next teams
    void send_results() override;
    bool ranks_before(const TeambasedPong_Player& a, const TeambasedPong_Player& b) const override;

private:
    // Phase management
    void update_round_prep_phase(int delta_time);
    void update_playing_phase(int delta_time);

    // Round management
    // The players still in the game, in client_id order
    std::vector<Client*> active_clients() const;
    void prepare_next_round_teams(); // Assigns teams for NEXT round
    void calculate_team_input();

    void send_host_update();
    void send_player_update(Client* client);
    // Shows team assignments before the round, with the time left. Sent when a round starts, when
    // the shown second changes, when a roster changes and to a resumed client
    void send_round_prep_update(const std::function<bool(Client*)>& filter);
    bool in_round_prep() const;
};

#endif //PEOPLEPARTY_BACKEND_TEAMBASED_PONG_MINIGAME_H
