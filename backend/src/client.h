#ifndef CLIENT_H
#define CLIENT_H
#include <uWebSockets/WebSocket.h>
#include <chrono>

#include "party.h"
#include "util/typedefs.h"
#include "util/client_order.h"

class Party;

class Client {
 public:
  int client_id;
  std::string name;
  Party *party;
  bool isHost = false;
  bool isSpectating = true;
  WS* ws;
  // Reconnect support: a closed socket detaches the client instead of destroying it, so every
  // Client* held by the game stays valid while the player reconnects via /resume/:room/:token.
  std::string session_token;
  bool detached = false;
  std::chrono::steady_clock::time_point detached_at;
  // Removed from its party (ClientRepository::RemoveClient): hidden from every lookup, but kept
  // alive until the party ends, because a running minigame may still hold this Client*
  bool removed = false;
  // A scenario bot (dev only, Phase 2c): no socket and never detached, so never swept; its input
  // comes from the ScenarioDirector
  bool scripted = false;

 public:
  Client();
  Client(const std::string name, Party* party);
  Client(const std::string name, Party* party, WS* ws);
  void send(const uint8_t* payload, const size_t size,
            uWS::OpCode opcode = uWS::BINARY) const;
  void send(const std::string& payload, uWS::OpCode opcode = uWS::BINARY) const;
};
bool operator==(const Client& a, const Client& b);
std::ostream& operator<<(std::ostream& stream, const Client& client);
int generate_client_id();
std::string generate_session_token();

#endif  // CLIENT_H
