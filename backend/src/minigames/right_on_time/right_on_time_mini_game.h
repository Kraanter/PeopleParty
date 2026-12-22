#ifndef PEOPLEPARTY_BACKEND_RIGHT_ON_TIME_MINIGAME_H
#define PEOPLEPARTY_BACKEND_RIGHT_ON_TIME_MINIGAME_H

#include <array>
#include <vector>
#include "../round_minigame.h"

struct RightOnTime_Player : RoundPlayer {
    using RoundPlayer::RoundPlayer;
    std::array<int, 3> diffs{}; // per round: the stopped time minus the target (ms); the target if not stopped
    int total_diff = 0;         // the sum of |diff| over the rounds played
    std::array<bool, 3> missed{}; // per round: not stopped in time (its diff is then the target)
};

struct RightOnTime_Target {
    int target;  // ms after the round start
    int fadeout; // ms after the round start: from then on the clock is hidden
};

// 3 rounds: stop the clock as close to the target as possible. The play phase ends at target + 10 s
// (a secret: the countdown is hidden) or once everyone stopped; the round result goes to the host.
class RightOnTime_Minigame : public RoundMiniGame<RightOnTime_Player> {
private:
    std::vector<RightOnTime_Target> targets;
    int elapsed = 0; // ms into the current round
public:
    RightOnTime_Minigame(Game *game);
    std::string get_display_name() override { return "Right On Time"; };
    std::string get_camel_case_name() override { return "rightOnTime"; };
    std::string get_description() override { return "Stop the clock when the time is right, should be easy right?"; };
    // Read by the dev scenarios (src/dev/scenarios)
    // The current round's target time in ms (a submission scores `time - target`); 0 before round 1
    int current_target() const;
protected:
    void on_round_start(int round) override;
    void on_round_tick(int dt) override;
    void process_round_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_round_end(int round) override;
    void send_round_result() override;
    void send_results() override;
    bool ranks_before(const RightOnTime_Player& a, const RightOnTime_Player& b) const override;
private:
    const RightOnTime_Target& target() const { return targets[current_round - 1]; }
    void send_play_data();
};


#endif //PEOPLEPARTY_BACKEND_RIGHT_ON_TIME_MINIGAME_H
