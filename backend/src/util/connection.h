#ifndef PEOPLEPARTY_BACKEND_CONNECTION_H
#define PEOPLEPARTY_BACKEND_CONNECTION_H

#include "defines.h"

// The backend's port. nginx (nginx/default.conf) and the compose files expect it; only the test
// runner overrides it, through the PP_PORT environment variable (websocket.cpp)
inline constexpr int DEFAULT_PORT = 7899;

// How long a dropped socket may stay detached before the client is removed for good.
// Short on purpose: minigames are fast-paced and an absent player hurts playability.
inline constexpr int PLAYER_RECONNECT_GRACE = 15 SECONDS;
// When the host's grace runs out the whole party is destroyed.
inline constexpr int HOST_RECONNECT_GRACE = 30 SECONDS;

// Empty-frame heartbeat interval; the frontend closes and reconnects a socket silent for 12s
inline constexpr int HEARTBEAT_INTERVAL = 5 SECONDS;
// uWS idleTimeout (seconds) so a half-open socket is detected well within the grace period
inline constexpr unsigned short SOCKET_IDLE_TIMEOUT_SECONDS = 12;

// Application WebSocket close codes, mirrored in frontend/src/stores/confettiStore.ts
inline constexpr int CLOSE_PARTY_ENDED = 4000;
inline constexpr int CLOSE_SESSION_EXPIRED = 4001;
inline constexpr int CLOSE_SUPERSEDED = 4002;
// Sent BY the host page when it unloads (refresh / tab closed): end the party right away instead
// of waiting for a reconnect. A browser unload without it still arrives as 1001 (going away).
inline constexpr int CLOSE_HOST_LEFT = 4003;
inline constexpr int CLOSE_GOING_AWAY = 1001;

#endif //PEOPLEPARTY_BACKEND_CONNECTION_H
