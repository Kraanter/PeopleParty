#include "memorymixer_player.h"
#include "../../client.h"

MemoryMixer_Player::MemoryMixer_Player(Client* client) : client(client), client_id(client->client_id), submitted_x(-1), submitted_y(-1), finished_round(-1), eliminated(false) { }

bool MemoryMixer_Player::hasSubmitted() {
    return submitted_x != -1 && submitted_y != -1;
}

void MemoryMixer_Player::submit(int x, int y, std::int64_t now) {
    submitted_x = x;
    submitted_y = y;
    submitted_time = now;
}
