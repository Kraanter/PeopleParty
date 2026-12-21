#ifndef WEBSOCKET_H
#define WEBSOCKET_H

#include <string>

#include <uWebSockets/App.h>

// A room code from a /join or /resume path: 1 to 6 digits (party ids have 4), so the conversion
// can't overflow. False for anything else; party_id is set only on success.
bool parse_room_code(const std::string &room, int &party_id);

class WebSocket {
public:
  WebSocket();
  void init();
};

#endif  // WEBSOCKET_H
