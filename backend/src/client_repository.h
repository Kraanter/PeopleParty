#ifndef CLIENT_REPOSITORY_H
#define CLIENT_REPOSITORY_H

#include "client.h"

class ClientRepository {
 private:
  std::map<int, Client> clients;

 public:
  ClientRepository();
  Client* CreateClient(const std::string name, Party* party);
  Client* CreateClient(const std::string name, Party* party, WS* ws);
  // Removes the client from its party. close_code is sent to a still-attached socket (4000 = party
  // ended). The Client itself stays allocated, hidden from Get/Find, until ReleaseParty: a running
  // minigame may still hold its pointer.
  void RemoveClient(int client_id, int close_code = 1000);
  // Frees every client of the party, removed ones included. Only when the party ends.
  void ReleaseParty(int party_id);
  // Never inserts: nullptr for an unknown or removed id
  Client* Get(int client_id);
  // Also true for a removed client that isn't freed yet, so its id isn't reused
  bool contains(int client_id);
  bool contains(Client client);
  // Every client (removed ones excluded) the expression accepts
  std::vector<Client*> Find(const std::function<bool(Client*)>& expression);
  int size();
};

#endif  // CLIENT_REPOSITORY_H
