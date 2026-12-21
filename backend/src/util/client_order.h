#ifndef PEOPLEPARTY_BACKEND_CLIENT_ORDER_H
#define PEOPLEPARTY_BACKEND_CLIENT_ORDER_H

class Client;

// Orders Client* by client_id. Use it for every map or set keyed by Client*: plain pointer order
// is heap-address order, which differs between runs, so the same seed could play a different game
// (Phase 2c's scenarios replay games exactly). client_id is unique within a party until the party
// ends, removed clients included. Defined in client.cpp, where Client is complete.
struct ClientIdLess {
    bool operator()(const Client* a, const Client* b) const;
};

// A client's client_id, for headers that can't see a complete Client (client.h includes party.h,
// which includes game.h and every minigame header): RoundMiniGame keys its players by it
int client_id_of(const Client* client);

#endif //PEOPLEPARTY_BACKEND_CLIENT_ORDER_H
