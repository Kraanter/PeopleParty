#include "client.h"

#include "util/globals.h"
#include "party.h"

#include <iomanip>
#include <random>
#include <sstream>

Client::Client() : Client("", nullptr) {
}

Client::Client(const std::string name, Party* party) : Client(name, party, nullptr) {
}

Client::Client(const std::string name, Party* party, WS* ws) {
  this->client_id = generate_client_id();
  this->name = name;
  this->party = party;
  this->ws = ws;
  this->session_token = generate_session_token();
}

void Client::send(const uint8_t* payload, const size_t size,
                  uWS::OpCode opcode) const {
  // convert the received uint8_t to a char pointer to a string
  std::string dataAsString =
      std::string(reinterpret_cast<const char*>(payload), size);
  
  if (ws != nullptr) {
    ws->send(dataAsString, opcode);
  }
}

void Client::send(const std::string& payload, uWS::OpCode opcode) const {
  if (ws != nullptr) {
    ws->send(payload, opcode);
  }
}

bool operator==(const Client& a, const Client& b) { return &a == &b; }

bool ClientIdLess::operator()(const Client* a, const Client* b) const {
  return a->client_id < b->client_id;
}

int client_id_of(const Client* client) {
  return client->client_id;
}

std::ostream& operator<<(std::ostream& stream, const Client& client) {
  stream << client.name << " (" << client.party->party_id << ")";
  return stream;
}

int generate_client_id() {
  int id = 0;
  while (client_repository.contains(id)) id++;
  return id;
}

std::string generate_session_token() {
  std::random_device rd;
  std::ostringstream token;
  for (int i = 0; i < 4; i++) {
    token << std::hex << std::setw(8) << std::setfill('0') << rd();
  }
  return token.str();
}
