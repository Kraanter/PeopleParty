#ifndef PARTY_H
#define PARTY_H
#include <string>
#include <vector>

#include "game.h"
#include "client.h"
#include "partyprep/party_settings.h"
#include "util/countdown.h"

class Game;
class Client;

class Party {
 public:
  int party_id;
  Client *host;
  Game *game;
  PartySettings *settings;

 public:
  Party() : Party(false) {};
  Party(bool local_env);
  ~Party();
  void start_game();
  void stop_game();
  const std::vector<Client*> get_clients();
  Client* get_client(int client_id);
  const void send_message(const std::function<bool(Client*)>& expression, const std::string& message);
  const void
  send_gamestate(const std::function<bool(Client*)>& expression, flatbuffers::FlatBufferBuilder& builder, flatbuffers::Offset<> gamestate = 0);
  const void send_party_prep(const std::function<bool(Client*)>& expression, flatbuffers::FlatBufferBuilder& builder, flatbuffers::Offset<> partyprep_payload = 0);
  const void send_leaderboard(const std::function<bool(Client*)>& expression, flatbuffers::FlatBufferBuilder& builder, flatbuffers::Offset<> leaderboard_payload = 0);
  const void clients_changed(int client_id, bool joined);
 private:
  // The current state's countdown, stamped into every gamestate/party-prep/leaderboard message
  const Countdown* current_countdown();
};
// Finishes `builder` as a Message around `payload` and returns its bytes. A countdown with a
// public time-left is stamped into Message.timer; a null or non-public one leaves timer out.
std::string finish_message(flatbuffers::FlatBufferBuilder& builder, MessageType type, Payload payload_type,
                           flatbuffers::Offset<> payload, const Countdown* countdown);
std::ostream &operator<<(std::ostream &stream, Party &party);
int generate_party_id();

#endif  // PARTY_H
