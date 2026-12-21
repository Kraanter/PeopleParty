//
// Created by itssiem on 5/16/24.
//

#ifndef PEOPLEPARTY_BACKEND_CRAZYCOUNTING_PLAYER_H
#define PEOPLEPARTY_BACKEND_CRAZYCOUNTING_PLAYER_H

#include <cstdint>

class Client;

class CrazyCounting_Player {
public:
    // `now` is the game clock (Game::clock_ms)
    CrazyCounting_Player(Client* client, int target, std::int64_t now);
public:
    Client* client;
    bool submitted = false;
    std::int64_t last_changed;
private:
    int count = 0;
    int target;
public:
    int increment_count(std::int64_t now);
    int decrement_count(std::int64_t now);
    int get_count();
    void submit(std::int64_t now);
    // Ranks best-first: closest to the target, then submitted, then the earliest last change
    bool operator<(const CrazyCounting_Player& other) const;
};


#endif //PEOPLEPARTY_BACKEND_CRAZYCOUNTING_PLAYER_H
