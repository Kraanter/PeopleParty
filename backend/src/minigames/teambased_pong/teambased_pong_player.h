#ifndef PEOPLEPARTY_BACKEND_TEAMBASED_PONG_PLAYER_H
#define PEOPLEPARTY_BACKEND_TEAMBASED_PONG_PLAYER_H

// Not client.h: it includes party.h → game.h → this game's header (the include cycle
// util/client_order.h describes)
#include "../round_minigame.h"
#include "teambased_pong_enums.h"

struct TeambasedPong_Player : RoundPlayer {
    using RoundPlayer::RoundPlayer;
    Team team = Team::SPECTATOR;  // this round's team, or the next round's while the round result shows
    int played_matches = 0;       // matches won
    float joystick_y = 0.0f;      // -1 to 1, input from joystick
};

#endif //PEOPLEPARTY_BACKEND_TEAMBASED_PONG_PLAYER_H
