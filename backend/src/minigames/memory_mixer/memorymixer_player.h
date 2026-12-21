#ifndef MEMORYMIXER_PLAYER_H
#define MEMORYMIXER_PLAYER_H

#include <cstdint>

#include "../round_minigame.h"

// `submitted` (RoundPlayer) marks a pick this round; a re-tap overwrites it
struct MemoryMixer_Player : RoundPlayer {
    using RoundPlayer::RoundPlayer;
    int submitted_x = -1;
    int submitted_y = -1;
    std::int64_t submitted_time = 0; // game->clock_ms() of the last submission
};

#endif //MEMORYMIXER_PLAYER_H
