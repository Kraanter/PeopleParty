#include "websocket.h"

#include <cstdlib>

#include "client.h"
#include "util/flatbuffer/flatbuffer_message_builder.h"
#include "util/globals.h"
#include "util/socketdata.h"
#include "util/connection.h"
#include "util/game_loop.h"
#include "util/player_name.h"
#include "dev/scenario_director.h"
#include "dev/scenarios/scenarios.h"

// Dev only: the scenario every hosted party plays (PP_SCENARIO=<name>), else nullptr. Production
// never sets the variable.
const Scenario *live_scenario = nullptr;

// Resolves PP_SCENARIO once at startup. An unknown name stops the server with the list of names.
void load_live_scenario() {
  const char *name = std::getenv("PP_SCENARIO");
  if (name == nullptr || *name == '\0') return;

  live_scenario = find_scenario(name);
  if (live_scenario == nullptr) {
    std::cout << "unknown PP_SCENARIO '" << name << "', available:";
    for (const Scenario &scenario : all_scenarios()) std::cout << " " << scenario.name;
    std::cout << std::endl;
    std::exit(1);
  }
  std::cout << "scenario mode: every hosted party plays " << live_scenario->name
            << " (press Start; Start again after the leaderboard replays it)" << std::endl;
}

void send_heart_beats() {
  std::vector<Party*> parties = party_repository.GetParties();

  for (auto &party : parties) {
    party->send_message([](Client* client) { return true; }, "");
  }
}

void notify_host(Party *party, const std::string &name, ConnectionState state) {
  if (party == nullptr) return;
  party->send_message([](Client *client) { return client->isHost; },
                      FlatbufferMessageBuilder::buildConnectionMessage(name, state));
}

// Closes every player socket with CLOSE_PARTY_ENDED and destroys the party
void end_party(int party_id) {
  if (!party_repository.contains(party_id)) return;
  party_repository[party_id]->stop_game();
  party_repository.RemoveParty(party_id);
  // Every timer of the party's states is gone now; a count that keeps growing means a finished
  // state left a timer running
  std::cout << "party " << party_id << " ended, " << GameLoop::timer_count() << " timers left (all parties)" << std::endl;
}

// A GameLoop task (every second, on the loop thread). Removes players, and destroys the party of a
// host, whose socket has been detached for longer than the grace period.
void sweep_detached_clients() {
  auto now = std::chrono::steady_clock::now();
  std::vector<int> expired_players;
  std::vector<int> expired_parties;

  // Scenario bots are never detached; skip them anyway, they have no socket to come back on
  for (Client *client : client_repository.Find([](Client *c) { return c->detached && !c->scripted; })) {
    auto detached_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - client->detached_at).count();
    if (client->isHost) {
      if (detached_ms >= HOST_RECONNECT_GRACE && client->party != nullptr) {
        expired_parties.push_back(client->party->party_id);
      }
    } else if (detached_ms >= PLAYER_RECONNECT_GRACE) {
      expired_players.push_back(client->client_id);
    }
  }

  for (int party_id : expired_parties) {
    std::cout << "host did not reconnect, removing party " << party_id << std::endl;
    end_party(party_id);
  }

  for (int client_id : expired_players) {
    Client *client = client_repository.Get(client_id);
    if (client == nullptr) continue;  // already removed with its party
    notify_host(client->party, client->name, ConnectionState_Left);
    client_repository.RemoveClient(client_id);
  }
}

WebSocket::WebSocket() {
  this->init();
}

void send_host_message(WS *ws) {
  Client *client = ws->getUserData()->client;
  client->send(FlatbufferMessageBuilder::buildHostMessage(ws->getUserData()->party_id, client->session_token));
}

void send_join_message(WS *ws) {
  Client *client = ws->getUserData()->client;
  client->send(FlatbufferMessageBuilder::buildJoinMessage(client->session_token));
}

// Close handler for every route: keep the client (and every Client* the game holds) alive, just
// without a socket, so it can be resumed. sweep_detached_clients() removes it after the grace.
void detach_client(WS *ws, int code) {
  Client *client = ws->getUserData()->client;
  if (client == nullptr) return;  // already removed, superseded by a newer socket, or failed resume
  ws->getUserData()->client = nullptr;
  if (client->ws != ws) return;

  // The host deliberately left (refresh / closed the tab): end the party now, like before
  // reconnect support. Only a lost connection gets the reconnect grace period.
  if (client->isHost && (code == CLOSE_HOST_LEFT || code == CLOSE_GOING_AWAY)) {
    client->ws = nullptr;
    std::cout << "host left, removing party " << client->party->party_id << std::endl;
    end_party(client->party->party_id);
    return;
  }

  client->ws = nullptr;
  client->detached = true;
  client->detached_at = std::chrono::steady_clock::now();

  if (client->isHost) {
    if (client->party != nullptr && client->party->game != nullptr) {
      client->party->game->host_disconnected();
    }
  } else {
    notify_host(client->party, client->name, ConnectionState_Disconnected);
  }
}

void process_message(WS *ws, std::string_view message) {
  const uint8_t *buffer = reinterpret_cast<const uint8_t *>(message.data());
  auto parsedMessage = GetMessage(buffer);

  // if (!VerifyMessageBuffer(flatbuffers::Verifier(buffer, message.size()))) {
  //   std::cout << "Message verification failed" << std::endl;
  //   return;
  // }

  if (ws->getUserData()->client == nullptr) return;
  if (!party_repository.contains(ws->getUserData()->party_id)) return;

  Game* targetGame = party_repository[ws->getUserData()->party_id]->game;
  if (targetGame == nullptr) {
    return;
  }

  targetGame->process_input(parsedMessage, ws->getUserData()->client);
}

bool is_numeric(const std::string &s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), ::isdigit);
}

bool parse_room_code(const std::string &room, int &party_id) {
  // A longer number would make std::stoi throw, and an uncaught exception ends the server
  if (!is_numeric(room) || room.size() > 6) return false;
  party_id = std::stoi(room);
  return true;
}

// The port to listen on: PP_PORT if set (the test runner gives every backend its own port),
// otherwise DEFAULT_PORT, which nginx and the compose files expect
int listen_port() {
  const char *value = std::getenv("PP_PORT");
  if (value == nullptr || *value == '\0') return DEFAULT_PORT;

  char *end = nullptr;
  long port = std::strtol(value, &end, 10);
  if (*end != '\0' || port < 1 || port > 65535) {
    std::cout << "invalid PP_PORT '" << value << "', using " << DEFAULT_PORT << std::endl;
    return DEFAULT_PORT;
  }
  return (int) port;
}

void WebSocket::init() {
  // One thread for everything: the timer on this thread's uWS loop (the one the App below runs on)
  // drives every game's tick and these tasks
  load_live_scenario();
  GameLoop::start();
  GameLoop::every(HEARTBEAT_INTERVAL, send_heart_beats);
  GameLoop::every(1 SECONDS, sweep_detached_clients);

  const int port = listen_port();

  uWS::SSLApp()
      // Catch all route
      .any("/*", [](auto *res, auto *req) {
        std::cout << "catch all route" << std::endl;
        res->writeStatus("404");
        res->write("Not Found");
        res->end();
      })
      .ws<SocketData>(
          "/join/:room/:name",
          {/* Handlers */
           .idleTimeout = SOCKET_IDLE_TIMEOUT_SECONDS,
           .upgrade =
               [](auto *res, uWS::HttpRequest *req, auto *context) {
                std::cout << "connection started with join" << std::endl;

                std::string room = std::string(req->getParameter("room"));
                // The name segment is percent-encoded: decoded and checked once here, and stored and
                // sent plain from then on (util/player_name.h)
                std::optional<std::string> name = normalize_player_name(req->getParameter("name"));

                int party_id = 0;
                if (!parse_room_code(room, party_id) || !name) {
                  res->writeStatus("400");
                  res->write("Invalid parameters");
                  res->end();
                  return;
                }

                 if(!party_repository.contains(party_id)) {
                     res->writeStatus("400");
                     res->write("Invalid room code");
                     res->end();
                     return;
                 }

                 // A scenario party replays one scripted game: a real player would change it
                 Game *party_game = party_repository[party_id]->game;
                 if (party_game != nullptr && party_game->scenario() != nullptr) {
                   res->writeStatus("400");
                   res->write("Scenario party, joining is disabled");
                   res->end();
                   return;
                 }

                 // Unique among the party's players (a detached player's name stays reserved), on
                 // the plain name. The host isn't a player, so its internal name doesn't count
                 bool unique_name = true;
                 for (auto &client : party_repository[party_id]->get_clients()) {
                   if (!client->isHost && client->name == *name) {
                     unique_name = false;
                     break;
                   }
                 }

                 if (!unique_name) {
                   res->writeStatus("400");
                   res->write("Invalid name, already in use");
                   res->end();
                   return;
                 }

                 Client *c = client_repository.CreateClient(*name, party_repository[party_id]);
                 // Detached until .open attaches the socket, so an aborted upgrade gets swept
                 c->detached = true;
                 c->detached_at = std::chrono::steady_clock::now();

                 res->template upgrade<SocketData>(
                     {.client = c, .party_id = party_id},
                     req->getHeader("sec-websocket-key"),
                     req->getHeader("sec-websocket-protocol"),
                     req->getHeader("sec-websocket-extensions"), context);
               },
           .open =
               [](auto *ws) {
                 // open runs synchronously inside upgrade(), so the client created there still exists
                 Client *client = ws->getUserData()->client;
                 client->ws = ws;
                 client->detached = false;
                 send_join_message(ws);
               },
           .message =
               [](auto *ws, std::string_view message, uWS::OpCode opCode) {
                 process_message(ws, message);
               },
           .close =
               [](auto *ws, int code, std::string_view /*message*/) {
                 detach_client(ws, code);
               }})
      .ws<SocketData>(
          "/host",
          {/* Handlers */
           .idleTimeout = SOCKET_IDLE_TIMEOUT_SECONDS,
           .upgrade =
               [](auto *res, uWS::HttpRequest * req, auto *context) {
                 // 'req->getHeader("host")' outputs on local 'localhost:localhost:5173'
                 res->template upgrade<SocketData>(
                     {.isLocalhost = req->getHeader("host").find("localhost") != std::string::npos},
                     req->getHeader("sec-websocket-key"),
                     req->getHeader("sec-websocket-protocol"),
                     req->getHeader("sec-websocket-extensions"), context);
               },
           .open =
               [](auto *ws) {
                 std::cout << "connection started with host" << std::endl;

                 Party *p = party_repository.CreateParty(ws->getUserData()->isLocalhost);
                 Client *c = client_repository.CreateClient("HOST", p, ws);
                 c->isHost = true;
                 p->host = c;

                 ws->getUserData()->client = c;
                 ws->getUserData()->party_id = p->party_id;

                 send_host_message(ws);
                 p->start_game();
                 if (live_scenario != nullptr) {
                   p->game->attach_scenario(*live_scenario);
                 }
               },
           .message =
               [](auto *ws, std::string_view message, uWS::OpCode opCode) {
                 process_message(ws, message);
               },
           .close =
               [](auto *ws, int code, std::string_view /*message*/) {
                 // A lost connection keeps the party for HOST_RECONNECT_GRACE; a deliberate leave ends it
                 detach_client(ws, code);
               }})
      .ws<SocketData>(
          "/resume/:room/:token",
          {/* Handlers */
           .idleTimeout = SOCKET_IDLE_TIMEOUT_SECONDS,
           .upgrade =
               [](auto *res, uWS::HttpRequest *req, auto *context) {
                 std::string room = std::string(req->getParameter("room"));
                 std::string token = std::string(req->getParameter("token"));

                 int party_id = 0;
                 if (!parse_room_code(room, party_id) || token.empty()) {
                   res->writeStatus("400");
                   res->write("Invalid parameters");
                   res->end();
                   return;
                 }
                 Client *match = nullptr;
                 if (party_repository.contains(party_id)) {
                   for (Client *client : party_repository[party_id]->get_clients()) {
                     if (client->session_token == token) {
                       match = client;
                       break;
                     }
                   }
                 }

                 // A half-open socket can still be attached (e.g. the phone switched networks):
                 // the new connection wins, the old one is told it was superseded
                 if (match != nullptr && match->ws != nullptr) {
                   WS *old_ws = match->ws;
                   match->ws = nullptr;
                   old_ws->getUserData()->client = nullptr;
                   old_ws->end(CLOSE_SUPERSEDED);
                 }

                 // Always upgrade, so a failed resume can be answered with a clear close code
                 // instead of an opaque failed handshake
                 res->template upgrade<SocketData>(
                     {.client = match, .party_id = party_id},
                     req->getHeader("sec-websocket-key"),
                     req->getHeader("sec-websocket-protocol"),
                     req->getHeader("sec-websocket-extensions"), context);
               },
           .open =
               [](auto *ws) {
                 Client *client = ws->getUserData()->client;
                 // open runs synchronously inside upgrade(); null means the token matched nobody
                 if (client == nullptr) {
                   ws->getUserData()->client = nullptr;
                   ws->send(FlatbufferMessageBuilder::buildResumeMessage(false, ws->getUserData()->party_id, false, ""), uWS::BINARY);
                   ws->end(CLOSE_SESSION_EXPIRED);
                   return;
                 }

                 client->ws = ws;
                 client->detached = false;
                 std::cout << "client resumed: " << client->name << std::endl;

                 client->send(FlatbufferMessageBuilder::buildResumeMessage(true, client->party->party_id, client->isHost, client->name));
                 if (client->party->game != nullptr) {
                   client->party->game->client_resumed(client);
                 }
                 if (!client->isHost) {
                   notify_host(client->party, client->name, ConnectionState_Reconnected);
                 }
               },
           .message =
               [](auto *ws, std::string_view message, uWS::OpCode opCode) {
                 process_message(ws, message);
               },
           .close =
               [](auto *ws, int code, std::string_view /*message*/) {
                 detach_client(ws, code);
               }})
      .listen(port,
              [port](auto *listen_socket) {
                if (listen_socket) {
                  std::cout << "Listening on port " << port << std::endl;
                } else {
                  std::cout << "failed to listen on port " << port << std::endl;
                }
              })
      .run();
}
