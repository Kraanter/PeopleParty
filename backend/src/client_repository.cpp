#include "client_repository.h"

#include "util/game_loop.h"

ClientRepository::ClientRepository() {}

Client* ClientRepository::CreateClient(const std::string name,
                                       Party* party) {
    return CreateClient(name, party, nullptr);
}

Client* ClientRepository::CreateClient(const std::string name,
                                       Party* party, WS* ws) {
  assert_loop_thread();
  Client client = Client(name, party, ws);
  clients[client.client_id] = client;
  party->clients_changed(client.client_id, true);
  return &clients[client.client_id];
}

void ClientRepository::RemoveClient(int client_id, int close_code) {
    assert_loop_thread();
    auto it = clients.find(client_id);
    if (it == clients.end() || it->second.removed) return;
    Client& client = it->second;

    if (client.ws != nullptr) {
        // Unlink the socket first so its close handler (run synchronously by end()) ignores it
        WS* ws = client.ws;
        client.ws = nullptr;
        ws->getUserData()->client = nullptr;
        ws->end(close_code);
    }

    // Notify while the client is still visible, so the game can still resolve it (leaderboard cleanup)
    if (client.party != nullptr) {
        client.party->clients_changed(client_id, false);
    }

    if (client.party == nullptr) {
        clients.erase(it);
        return;
    }
    // Keep it allocated until the party ends: a minigame may still hold this Client* (its sends
    // skip it: it has no socket and isn't a party member any more)
    client.removed = true;
    client.detached = true;
}

void ClientRepository::ReleaseParty(int party_id) {
    assert_loop_thread();
    for (auto it = clients.begin(); it != clients.end();) {
        if (it->second.party != nullptr && it->second.party->party_id == party_id) {
            it = clients.erase(it);
        } else {
            ++it;
        }
    }
}

Client* ClientRepository::Get(int client_id) {
    auto it = clients.find(client_id);
    if (it == clients.end() || it->second.removed) return nullptr;
    return &it->second;
}

bool ClientRepository::contains(int client_id) {
  return clients.contains(client_id);
}

bool ClientRepository::contains(Client client) {
  return clients.contains(client.client_id);
}

std::vector<Client*> ClientRepository::Find(const std::function<bool(Client*)>& expression) {
  std::vector<Client*> result;
  for (auto& [_, client] : clients) {
    if (client.removed) continue;
    if (expression(&client)) {
      result.push_back(&client);
    }
  }
  return result;
}

int ClientRepository::size() {
    return clients.size();
}
