#ifndef WEBSOCKET_H
#define WEBSOCKET_H

#include <uWebSockets/App.h>
#include "util/thread_timer.h"

class WebSocket {
public:
  WebSocket();
  ~WebSocket();
  void init();
private:
  ThreadTimer timer;
  ThreadTimer sweep_timer;
};

#endif  // WEBSOCKET_H
