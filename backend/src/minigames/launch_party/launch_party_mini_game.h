#ifndef PEOPLEPARTY_BACKEND_LAUNCH_PARTY_MINIGAME_H
#define PEOPLEPARTY_BACKEND_LAUNCH_PARTY_MINIGAME_H

#include <array>
#include <cstdint>
#include "../round_minigame.h"

// A reaction time not set yet this round (also what the phone shows as "no time")
inline constexpr int LAUNCH_PARTY_PENDING = -10000;

struct LaunchParty_Player : RoundPlayer {
    using RoundPlayer::RoundPlayer;
    int reaction = LAUNCH_PARTY_PENDING; // this round (ms); a false start or no press is a penalty
    std::array<int, 2> times{};          // per round played
    int total = 0;                       // the sum of `times`: lowest wins
    int lag_time = 0;                    // measured once per minigame (the phone sends it only once)
};

enum class LaunchParty_Phase : std::uint8_t { LIGHTS, WAIT_FOR_GREEN, GREEN };

// 2 scored rounds, summed. Each round: 4 lights in 4 s, a secret random wait, then green for 5 s.
// Pressing before green is a false start (5 s + the wait left), not pressing costs 10 s. A round
// ends once everyone has pressed.
class LaunchParty_Minigame : public RoundMiniGame<LaunchParty_Player> {
private:
    LaunchParty_Phase phase = LaunchParty_Phase::LIGHTS;
    int lights_time = 0;          // ms of LIGHTS left
    int wait_for_green_time = 0;  // ms of WAIT_FOR_GREEN left (random per round)
    int green_time = 0;           // ms of GREEN left
    std::int64_t phase_start = 0; // game->clock_ms() when WAIT_FOR_GREEN or GREEN began
public:
    LaunchParty_Minigame(Game *game);
    std::string get_display_name() override { return "Launch Party"; };
    std::string get_camel_case_name() override { return "launchParty"; };
    std::string get_description() override { return "Test your reaction time!"; };
    void client_resumed(Client* client) override;
protected:
    void on_round_start(int round) override;
    void on_round_tick(int dt) override;
    void process_round_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_round_end(int round) override;
    void send_round_result() override;
    void send_results() override;
    bool ranks_before(const LaunchParty_Player& a, const LaunchParty_Player& b) const override;
private:
    int lights_on() const;
    void send_lights(const std::function<bool(Client*)>& filter);
    void send_player_time(const LaunchParty_Player& player, int time);
    void send_result_payload(const std::vector<const LaunchParty_Player*>& ordered, bool totals);
};


#endif //PEOPLEPARTY_BACKEND_LAUNCH_PARTY_MINIGAME_H
