#include "party_repository.h"

#include "util/globals.h"
#include "util/connection.h"
#include "util/game_loop.h"

PartyRepository::PartyRepository() {}

Party* PartyRepository::CreateParty(bool local_env) {
  Party* p = new Party(local_env);
  parties[p->party_id] = *p;
  return &parties[p->party_id];
}

void PartyRepository::RemoveParty(int party_id) {
  // Never from inside a timer callback: see Party::stop_game()
  assert(!GameLoop::in_timer_callback());
  auto it = parties.find(party_id);
  if (it == parties.end()) return;
  Party* p = &it->second;

  // remove every client in the party; still-connected sockets are told the party ended
  std::vector<Client*> clients = p->get_clients();
  for (int i = 0; i < clients.size(); i++) {
    client_repository.RemoveClient(clients[i]->client_id, CLOSE_PARTY_ENDED);
  }
  // Then free them all, with the players removed earlier: nothing can hold their pointers now
  // (end_party deleted the game first)
  client_repository.ReleaseParty(party_id);

  parties.erase(party_id);
}

bool PartyRepository::contains(Party party) {
  return parties.contains(party.party_id);
}

bool PartyRepository::contains(int party_id) {
  return parties.contains(party_id);
}

Party* PartyRepository::operator[](int party_id) { return &parties[party_id]; }

std::vector<Party*> PartyRepository::GetParties() {
  std::vector<Party*> party_list;
  for (auto& party : parties) {
    party_list.push_back(&party.second);
  }
  return party_list;
}
