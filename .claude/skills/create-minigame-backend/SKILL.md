---
name: create-minigame-backend
description: "Implement the C++ backend for a new PeopleParty minigame. Use when: creating minigame backend code, implementing game logic in C++, adding a new game to the backend, wiring a minigame into the game loop, or working on backend minigame lifecycle/physics/timers."
---

# Create Minigame Backend

> **Lifecycle changed (Phase 2b) — follow `docs/backend-infrastructure-plan.md`, not the code
> samples below.** `ThreadTimer`, `start_introduction`/`start_minigame`/`start_result`,
> `pause`/`resume`, `update`/`update_interval` and `send_minigame_introduction` are gone. A minigame
> now declares its tick (`: MiniGame(game, 33)`), implements `on_start()`, `on_tick(int dt)`,
> `send_results()`, `process_input(const MiniGamePayloadType*, Client*)` and `getMinigameResult()`,
> and calls `end_game(linger)` when it's over; the base runs the intro, the result screen and pause.
> Send with `send<T>(filter, builder, payload)`, rank with `rank_by` (`util/ranking.h`), draw random
> numbers with `pp::` (`util/random.h`) and read time with `game->clock_ms()`. `CLAUDE.md`
> ("Game state machine") has the contract; `minigames/business_bailout` and
> `minigames/crazy_counting` are short migrated examples. **A game played in rounds** (Phase 3)
> derives from `RoundMiniGame<Player>` (`minigames/round_minigame.h`) instead: it implements the
> round hooks (`on_round_start`, `on_round_tick`, `process_round_input`, `on_round_end`,
> `send_round_result`, `ranks_before`) and the template runs the round loop; see `CLAUDE.md` and
> `minigames/right_on_time` / `minigames/launch_party` (fixed rounds), `minigames/shell_shuffle` /
> `minigames/memory_mixer` / `minigames/teambased_pong` (elimination). The phase-enum `update()`
> pattern and the reference-game notes below predate this and describe the old code (Phase 5
> rewrites them). **Registering a game** (Phase 4) is one line in
> `backend/src/minigames/minigame_registry.cpp`, which also holds its player limits (see Step 10);
> `game.h`/`game.cpp` and the constructor no longer mention minigames or `min_players`. The rest of
> this skill (file layout, schemas, naming, payloads) still applies.

Implement the full C++ backend for a new PeopleParty minigame — lifecycle management, game
states, physics, timers, FlatBuffer serialization, and wiring into the game loop.

## When to Use

- User asks to create a new minigame backend
- User asks to implement game logic in C++
- User asks to add a new game to the backend
- User asks to wire a minigame into the game loop
- User asks to work on backend minigame code (lifecycle, physics, timers)

## Procedure

### Step 1 — Gather Context

Before writing any code, read existing implementations to match established patterns. Read BOTH
`.h` and `.cpp` files for each.

**Required reading — base classes** (read first, in full):
- `backend/src/minigames/minigame.h` and `minigame.cpp` — the `MiniGame` class
- `backend/src/game_state.h` — the `GameState` base class that `MiniGame` extends

Read these two together and note the split carefully — it's easy to misattribute:
- `GameState` declares the pure virtuals `process_input(const Message*, Client*)` and
  `clients_changed(int client_id, bool joined)`, a protected non-virtual `finished()`, and the
  tick/countdown members (`tick_interval`, `countdown`, `start()`, `tick(int)`) that `Game` drives.
  Minigames don't use those yet (Phase 2a of `docs/backend-infrastructure-plan.md`): `MiniGame`
  passes `tick_interval` 0 and drives itself with `ThreadTimer`s until Phase 2b.
- `MiniGame` extends `GameState` and adds its own pure virtuals: `start_introduction()`,
  `start_minigame()`, `start_result()`, `pause()`, `resume()`, `update(int delta_time)`,
  `getMinigameResult()`,
  `get_display_name()`, `get_camel_case_name()`, `get_description()`, plus a protected pure
  virtual `process_input(const MiniGamePayloadType*, Client*)` (a *different* overload from
  `GameState`'s `Message*` one — `MiniGame` already implements the `Message*` overload in
  `minigame.cpp`, dispatching into the `MiniGamePayloadType*` one you write).
- `finished()` is implemented for you (`GameState` → `Game::state_finished`): `Game` records the
  leaderboard placement from `getMinigameResult()` and moves to the leaderboard at its next safe
  point, after your callback returns. **Your minigame calls `finished()` once, it can't override it.**
- `MiniGame` overrides `start()` to call `start_introduction()` — `Game` calls it when the minigame
  becomes current. Pausing goes through `GameState::set_paused`, which calls your `pause()`/`resume()`.
- **`clients_changed(int, bool)` is a `GameState` responsibility, not a `MiniGame` one** — every
  concrete minigame must implement it even though it isn't declared in `minigame.h`. `update(int)`
  and the `update_interval` member are declared on `MiniGame`.
- `introduction_update(int dt)` is **not part of either base class** — it's a convention every
  existing minigame reinvents as a private helper called from its own introduction timer. Feel
  free to name it something else, but following the convention keeps the codebase consistent.
- Defaults from `MiniGame`: `introduction_time = 7 SECONDS`, plus a protected `ThreadTimer timer` member you can reuse instead
  of declaring your own if one timer is enough.

**Required reading — reference games** (read ALL files in each directory):
- `backend/src/minigames/teambased_pong/` — multi-phase rounds (ROUND_PREP → PLAYING →
  ROUND_RESULT), Box2D physics, team management, elimination, averaged joystick input. Note: this
  game's own files use `_minigame.h/.cpp` (no second underscore) and class suffix `_MiniGame` —
  check the exact filename before assuming.
- `backend/src/minigames/shell_shuffle/` — newest addition; phase-enum pattern, Allman-style
  formatting throughout, clean reference for a simpler phase-based game
- `backend/src/minigames/highway_hustle/` — entity-based with map class, moving entities, joystick
  input, custom AABB collision, obstacle spawning, lane system
- `backend/src/minigames/marble_mania/` — Box2D physics with gravity, procedural map generation,
  placement + simulation phases, PHYSICS_SCALE coordinate scaling. Its map class
  (`marble_mania_map.h/.cpp`) is the one exception to the "raw pointers only" rule below — it uses
  `std::unique_ptr`/`make_unique` internally. Don't take that as license to use smart pointers
  elsewhere; every other minigame in the codebase uses raw pointers.

**Recommended reading — additional patterns** (scan `.h` files):
- `backend/src/minigames/unscrambled/` — multi-round with round phases, word data management
- `backend/src/minigames/memory_mixer/` — grid-based, elimination, round progression, `build_grid()`
  reusable builder pattern
- `backend/src/minigames/crazy_counting/` — simpler entity pattern with steering behaviors,
  `clients_changed` override
- `backend/src/minigames/right_on_time/` — multi-round timing game with per-round targets (class
  is `RightOnTime_Minigame`, note the lowercase `g`)
- `backend/src/minigames/rps_bracket/` — bracket/tournament, match management with stack-based
  results
- `backend/src/minigames/launch_party/` — reaction time, practice rounds, phase-based with lights,
  `std::chrono` timing (class is `LaunchParty_Minigame`, note the lowercase `g`)
- `backend/src/minigames/business_bailout/` — stock-market style, bail mechanic, fine-grained
  100ms updates (class is `BusinessBailout_Minigame`, note the lowercase `g`)

**Required reading — infrastructure**:
- `backend/src/minigames/minigame_registry.h/.cpp` — the one list of minigames (key, player limits,
  `local_only`, constructor)
- `backend/src/game.h` and `game.cpp` — `Game::add_minigames()` queue, `update_leaderboard()`,
  `next_state()`
- `backend/src/party.h` — `send_gamestate()`, `send_message()` signatures and filter lambda
  patterns
- `backend/src/util/thread_timer.h` — `setInterval()`, `setTimeout()`, `clear()`, `pause()`,
  `resume()`
- `backend/src/util/defines.h` — time DSL macros (`SECONDS`, `MILLISECONDS`, `MINUTES`)
- `backend/src/util/globals.h` — `party_repository`, `client_repository`
- `backend/src/util/flatbuffer/flatbuffer_message_builder.h` and `.cpp` — only used for handshake
  (Host/Join) messages, NOT minigame payloads

### Step 2 — Confirm Prerequisites

Before creating backend files, verify:
1. FlatBuffer schemas exist in `schemes/minigamedata/{GameName}/` — if not, create them first
   (use the `create-minigame-schemas` skill)
2. Schemas have been built (`npm run build:macos` or platform variant) so that
   `backend/src/flatbuffer/messageClass_generated.h` contains the generated types
3. Read `messageClass_generated.h` to find the exact `GameStateType_` and `GameStatePayload_`
   enum values for the new game's payloads

### Step 3 — Create Files

**Directory**: `backend/src/minigames/{game_name}/` (snake_case)

**Minimum files**:

| File | Contents |
|------|----------|
| `{game_name}_mini_game.h` | Main class header |
| `{game_name}_mini_game.cpp` | Main class implementation |

**Optional supporting files** (based on game complexity):

| File | When to add |
|------|-------------|
| `{game_name}_player.h` | Player data struct beyond simple map entry |
| `{game_name}_map.h` / `.cpp` | Separate map/world management (physics, entities, collision) |
| `{game_name}_entity.h` | Custom entity types |
| `{game_name}_enums.h` | Phase enums, team enums, game-specific constants |

**Naming — there is no single enforced rule, existing code is split**:
- File suffix: `_mini_game.h/.cpp` (highway_hustle, marble_mania, crazy_counting, memory_mixer,
  launch_party, right_on_time, shell_shuffle, unscrambled) vs `_minigame.h/.cpp` (business_bailout,
  rps_bracket, teambased_pong). Default to `_mini_game.h/.cpp` for new games — it's the majority.
- Class suffix: `_MiniGame` (most games) vs `_Minigame` (`BusinessBailout_Minigame`,
  `LaunchParty_Minigame`, `RightOnTime_Minigame`). Default to `_MiniGame` — it's the majority.
- Supporting classes: `{GameName}_{Role}` (e.g., `TeambasedPong_Player`, `TeambasedPong_Map`)

### Step 4 — Implement the Header

Use `#ifndef` header guards (NOT `#pragma once`):

```cpp
#ifndef PEOPLEPARTY_BACKEND_{GAME_NAME}_MINI_GAME_H
#define PEOPLEPARTY_BACKEND_{GAME_NAME}_MINI_GAME_H

// Created by {author} on {date}.

#include "../minigame.h"
#include "../../util/thread_timer.h"

class {GameName}_MiniGame : public MiniGame
{
public:
    {GameName}_MiniGame(Game* game);
    ~{GameName}_MiniGame() override;

    // Lifecycle — pure virtuals declared on MiniGame
    void start_introduction() override;
    void start_minigame() override;
    void start_result() override;
    void pause() override;
    void resume() override;
    std::vector<std::pair<Client*, int>> getMinigameResult() override;

    // Pure virtuals declared on GameState (MiniGame's base) — every minigame needs these too
    void update(int delta_time) override;
    void clients_changed(int client_id, bool joined) override;

    // Metadata — pure virtuals declared on MiniGame
    std::string get_display_name() override;
    std::string get_camel_case_name() override;
    std::string get_description() override;

protected:
    // Pure virtual declared on MiniGame — dispatches minigame-specific payloads
    void process_input(const MiniGamePayloadType* payload, Client* from) override;

private:
    // Timers — ALL must be .clear()-ed in destructor. `timer` is inherited from MiniGame;
    // declare extra ones here only if you need more than one.
    ThreadTimer introduction_timer;
    ThreadTimer minigame_timer;
    ThreadTimer result_timer;

    // Time constants — always use DSL macros
    int remaining_time = 60 SECONDS;
    const int result_time = 5 SECONDS;
    int delta_time;

    // Player data
    std::map<int, {GameName}_Player> players;

    // Send helpers
    void introduction_update(int dt);
    void send_host_update();
    void send_player_update(int client_id);
    void send_result_data();
};

#endif //PEOPLEPARTY_BACKEND_{GAME_NAME}_MINI_GAME_H
```

### Step 5 — Implement the Lifecycle

#### Constructor
```cpp
{GameName}_MiniGame::{GameName}_MiniGame(Game* game) : MiniGame(game)
{
    delta_time = 50;   // or: floor(1000 / target_fps)
}
```
Player limits are not set here: they go in the game's registry entry (Step 10).

#### Destructor — CRITICAL: clear ALL timers, delete ALL heap allocations
```cpp
{GameName}_MiniGame::~{GameName}_MiniGame()
{
    introduction_timer.clear();
    minigame_timer.clear();
    result_timer.clear();
    // delete any heap-allocated entities:
    // for (auto& [key, entity] : entities) { delete entity; }
    // delete map;
}
```

#### start_introduction()
```cpp
void {GameName}_MiniGame::start_introduction()
{
    update_interval = 500 MILLISECONDS;
    introduction_timer.setInterval([this]()
    {
        introduction_update(update_interval);
    }, update_interval);
}
```

#### introduction_update(dt) — your own private convention, not an override
```cpp
void {GameName}_MiniGame::introduction_update(int dt)
{
    introduction_time -= dt;
    send_minigame_introduction(
        get_camel_case_name(),
        introduction_time,
        get_display_name(),
        get_description()
    );
    if (introduction_time <= 0)
    {
        introduction_timer.clear();
        start_minigame();
    }
}
```

#### start_minigame()
```cpp
void {GameName}_MiniGame::start_minigame()
{
    update_interval = delta_time;
    // Populate players from game->get_clients()
    for (auto* client : game->get_clients())
    {
        if (client->party->host == client) continue;  // skip host
        players[client->client_id] = {GameName}_Player{client};
    }

    minigame_timer.setInterval([this]()
    {
        update(delta_time);
    }, delta_time);
}
```

#### update(dt) — implements the GameState pure virtual, main game loop
```cpp
void {GameName}_MiniGame::update(int dt)
{
    remaining_time -= dt;
    // Game logic here
    send_host_update();
    // Send per-player updates if needed

    if (remaining_time <= 0)
    {
        minigame_timer.clear();
        start_result();
    }
}
```

#### start_result()
```cpp
void {GameName}_MiniGame::start_result()
{
    send_result_data();
    result_timer.setTimeout([this]()
    {
        finished();  // implemented by MiniGame — updates leaderboard, advances Game state
    }, result_time);
}
```

#### getMinigameResult()
```cpp
std::vector<std::pair<Client*, int>> {GameName}_MiniGame::getMinigameResult()
{
    std::vector<std::pair<Client*, int>> results;
    // Sort players by score/placement
    // Push pairs of (client_ptr, placement_int) — 1 = first place
    return results;
}
```

#### Metadata methods
```cpp
std::string {GameName}_MiniGame::get_display_name() { return "Game Display Name"; }
std::string {GameName}_MiniGame::get_camel_case_name() { return "gameNameCamelCase"; }
std::string {GameName}_MiniGame::get_description() { return "Short description shown during intro."; }
```

#### clients_changed — implements the GameState pure virtual; empty unless mid-game join/leave handling needed
```cpp
void {GameName}_MiniGame::clients_changed(int client_id, bool joined) { }
```
A dropped player is not removed right away: its socket detaches and its `Client*` stays valid for
the reconnect grace period, so `clients_changed(id, false)` only fires once that runs out. If the
game sends one-shot state (an intro or a single question rather than a continuous stream),
optionally override `void client_resumed(Client* client) override` to resend it to just that
client after a reconnect — the default is a no-op.

#### pause / resume
```cpp
void {GameName}_MiniGame::pause()
{
    introduction_timer.pause();
    minigame_timer.pause();
    result_timer.pause();
}

void {GameName}_MiniGame::resume()
{
    introduction_timer.resume();
    minigame_timer.resume();
    result_timer.resume();
}
```

### Step 6 — Multi-Phase Games

For games with multiple phases (like teambased_pong or shell_shuffle), use a phase enum pattern:

```cpp
// In {game_name}_enums.h or at top of header:
enum class {GameName}Phase : uint8_t
{
    ROUND_PREP = 0,
    PLAYING = 1,
    ROUND_RESULT = 2
};
```

In `update()`, dispatch by phase:
```cpp
void {GameName}_MiniGame::update(int dt)
{
    switch (current_phase)
    {
        case {GameName}Phase::ROUND_PREP:
            update_round_prep_phase(dt);
            break;
        case {GameName}Phase::PLAYING:
            update_playing_phase(dt);
            break;
        case {GameName}Phase::ROUND_RESULT:
            update_round_result_phase(dt);
            break;
    }
}
```

Each phase manages its own timer, countdown, and transition to the next phase.

### Step 7 — FlatBuffer Serialization

#### Building and sending payloads

```cpp
void {GameName}_MiniGame::send_host_update()
{
    flatbuffers::FlatBufferBuilder builder;

    // 1. Create strings/vectors BEFORE the tables that reference them
    auto someString = builder.CreateString("value");
    // auto someVector = builder.CreateVector(data);

    // 2. Create the leaf payload
    auto payload = Create{GameName}HostPayload(builder, remaining_time, someString /*, ...*/);

    // 3. Wrap in MiniGamePayloadType with correct enum values
    auto miniGame = builder.CreateString(get_camel_case_name());
    auto gameStatePayload = CreateMiniGamePayloadType(builder,
        miniGame,
        GameStateType_{GameName}Host,          // from auto-generated enum
        GameStatePayload_{GameName}HostPayload, // from auto-generated union
        payload.Union());

    // 4. Send via party with filter lambda
    game->party->send_gamestate(
        [](Client* client) { return client->party->host == client; },  // host only
        builder,
        gameStatePayload.Union());
}
```

#### Common filter lambdas

| Target | Lambda |
|--------|--------|
| Host only | `[](Client* c) { return c->party->host == c; }` |
| Specific client | `[client_id](Client* c) { return c->client_id == client_id; }` |
| All clients | `[](Client* c) { return c == c; }` |

**IMPORTANT**: `GameStateType_` and `GameStatePayload_` values are auto-generated by `builder.sh`
from the schema table names (stripping `"Payload"` suffix). Read `messageClass_generated.h` to
find the exact enum values for your game.

#### Parsing incoming messages

```cpp
void {GameName}_MiniGame::process_input(const MiniGamePayloadType* payload, Client* from)
{
    switch (payload->gamestatetype())
    {
        case GameStateType_{GameName}PlayerInput:
        {
            auto input = payload->gamestatepayload_as_{GameName}PlayerInputPayload();
            // Handle input...
            break;
        }
        case GameStateType_JoystickData:
        {
            auto joystick = payload->gamestatepayload_as_JoystickDataPayload();
            float x = joystick->x();
            float y = joystick->y();
            // Handle joystick...
            break;
        }
        case GameStateType_JoystickEvent:
        {
            auto event = payload->gamestatepayload_as_JoystickEventPayload();
            // Handle start/stop...
            break;
        }
        default:
            break;
    }
}
```

### Step 8 — Box2D Physics (if needed)

Only `marble_mania` and `teambased_pong` currently use Box2D — it's not a dependency every
minigame needs. If your game needs physics, follow those two patterns:

```cpp
// Constants
static constexpr float PHYSICS_SCALE = 100.0f;
static constexpr float MAP_WIDTH = 800.0f;
static constexpr float MAP_HEIGHT = 600.0f;

// Coordinate conversion helpers
Vector2D ToPhysicsCoords(const Vector2D& world) const { return world / PHYSICS_SCALE; }
Vector2D ToWorldCoords(const Vector2D& physics) const { return physics * PHYSICS_SCALE; }

// World setup
b2Vec2 gravity(0.0f, 0.0f);  // or (0.0f, 9.8f) for platformers
b2World* world = new b2World(gravity);

// Body creation
b2BodyDef bodyDef;
bodyDef.type = b2_dynamicBody;  // or b2_staticBody, b2_kinematicBody
bodyDef.position.Set(x / PHYSICS_SCALE, y / PHYSICS_SCALE);
bodyDef.bullet = true;  // for fast-moving objects (CCD)
b2Body* body = world->CreateBody(&bodyDef);

// Stepping
world->Step(dt / 1000.0f, velocityIterations, positionIterations);
```

For custom collision handling, use a `b2ContactListener` subclass — see `PongContactListener` in
teambased_pong.

### Step 9 — Threading Rules

Everything runs on the single uWS event-loop thread: socket input and every timer callback
(`setInterval`, `setTimeout`), which `GameLoop` (`util/game_loop.h`) dispatches. `ThreadTimer`
keeps its name but spawns no thread. So `process_input` and `update` never run at the same time,
and no locks are needed.

- Send through `party->send_gamestate()` or `party->send_message()`; they send directly
- Never start a `std::thread` or sleep: it would block or race every party on the server
  (`assert_loop_thread()` catches the first)
- Never end a party from a timer callback (asserted); a minigame finishes with `finished()`

### Step 10 — Register the Minigame

After implementing the minigame, add one line to the table in
`backend/src/minigames/minigame_registry.cpp`, in alphabetical order, and include the game's header
at the top of that file (the only file that includes minigame headers):
```cpp
#include "{game_name}/{game_name}_mini_game.h"
...
        {.key = "{game_name}", .create = make<{GameName}_MiniGame>},
        // with player limits other than the defaults (min 1, max -1 = no limit):
        {.key = "{game_name}", .min_players = 2, .max_players = 12, .create = make<{GameName}_MiniGame>},
        // an unfinished game, listed only for a host on localhost:
        {.key = "{game_name}", .local_only = true, .create = make<{GameName}_MiniGame>},
```

The `key` is the **snake_case folder name** (`"{game_name}"`, e.g. `"shell_shuffle"`), **not** the
camelCase name: it's the settings key the host toggles. The game is constructed only when it's
played, after its player limits are checked, so a skipped game is never built. The limits reach the
host's settings screen through `FBMiniGameSetting`; the frontend keeps no copy.
`get_camel_case_name()` is a separate coupling: it must equal `camelCase({game_name})` and the
frontend component folder name. Build every payload's minigame string with
`builder.CreateString(get_camel_case_name())`, never a hardcoded copy.

Run `npm run check:minigames` at the repo root (also runs in CI): it verifies the camel name, the
frontend folder and both views, and that every minigame folder has exactly one registry entry whose
`make<Class>` is a class from that folder. A new minigame also needs a scenario in
`backend/src/dev/scenarios/` (`scenario-test` fails without one).

### Step 11 — Verify

After implementation:
1. Check all timers are `.clear()`-ed in the destructor
2. Check all `new`-allocated objects are `delete`-d in the destructor
3. Verify `get_camel_case_name()` matches the frontend component folder and FlatBuffer schema
   naming
4. Verify all `GameStateType_` and `GameStatePayload_` enum references match
   `messageClass_generated.h`
5. Build to check for compile errors: `cd backend/build && cmake --build .`
6. Confirm `update(int)` and `clients_changed(int, bool)` are both implemented — they're easy to
   forget since they aren't declared in `minigame.h` itself

## Quick Reference — Code Style

| Element | Convention | Example |
|---------|-----------|---------|
| Indentation | 4 spaces (minigame code); some core files use 2 | — |
| Braces | Mixed — Allman common, K&R common for ctors/dtors | match the file |
| Methods | snake_case | `start_introduction()`, `send_host_update()` |
| Variables | snake_case | `remaining_time`, `delta_time` |
| Classes | PascalCase + `_MiniGame` (majority) or `_Minigame` (3 exceptions) | `TeambasedPong_MiniGame` |
| Header guards | `#ifndef PEOPLEPARTY_BACKEND_{NAME}_H` | Not `#pragma once` |
| Time | DSL macros | `7 SECONDS`, `500 MILLISECONDS` |
| Memory | Raw pointers, manual new/delete (one exception: marble_mania_map) | No smart pointers elsewhere |
| File header | `// Created by {author} on {date}.` | — |
| Includes | `""` for project, `<>` for libraries | — |

## Common Pitfalls

- **Forgetting to clear timers in destructor** — causes crashes from dangling `this` captures
- **Forgetting the registry entry** — the game compiles but never appears in the settings or the
  queue (`npm run check:minigames` catches it)
- **Forgetting `update()`/`clients_changed()`** — they're inherited from `GameState`, not declared
  in `minigame.h`, so it's easy to overlook them when copying the "MiniGame virtuals" list
- **Wrong `GameStateType_` enum values** — always read `messageClass_generated.h` after schema
  build, never guess
- **Creating FlatBuffer strings after the table** — strings/vectors MUST be created before
  `Create{Table}()`
- **Blocking the loop** (`sleep`, a busy wait, a `std::thread`) — it freezes every party; use a
  countdown in `update()` instead
- **Not skipping host in player population** — host is a Client too; always check
  `client->party->host == client`
- **`get_camel_case_name()` mismatch** — must equal `camelCase({game_name})` and exactly match the
  frontend folder name (`npm run check:minigames` catches it)
- **camelCase registry key** — the `key` is the snake_case folder name (the check script catches
  a key with no matching folder)
