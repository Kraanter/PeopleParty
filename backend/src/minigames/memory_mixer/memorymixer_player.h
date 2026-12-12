#ifndef MEMORYMIXER_PLAYER_H
#define MEMORYMIXER_PLAYER_H


#include <cstdint>

class Client;

class MemoryMixer_Player {
public:
    MemoryMixer_Player(Client* client);
public:
    Client* client;
    int client_id;
    int submitted_x;
    int submitted_y;
    bool hasSubmitted();
    int finished_round;
    bool eliminated;
    std::int64_t submitted_time = 0; // game->clock_ms() of the last submission
private:
public:
    void submit(int x, int y, std::int64_t now);
};

#endif //MEMORYMIXER_PLAYER_H
