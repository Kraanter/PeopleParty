---
name: create-minigame-backend
description: "Implement the C++ backend for a new PeopleParty minigame: the MiniGame or RoundMiniGame<Player> class (fixed rounds or elimination), its tick, countdown and sends, the minigame registry entry (local_only while it's built) and the chaos bot; and, once the owner calls the game finished, finish it: the basic and crowd scenarios, the test row, the screens rows and the visual checks. Use when: creating minigame backend code, implementing game logic in C++, adding a new game to the backend, registering a minigame, finishing a minigame (removing local_only, writing its scenarios and tests), or working on backend minigame lifecycle/rounds/timers/physics."
---

# Create Minigame Backend

Implement the C++ backend of a new PeopleParty minigame on the shared infrastructure:
- the `MiniGame` lifecycle base (intro → playing → result, pause, resume);
- `RoundMiniGame<Player>` for games played in rounds;
- the minigame registry;
- the dev scenarios.

A minigame writes only its gameplay. It has no timers, threads, intro, pause or result-screen code of
its own.

## Two steps: build, then finish

**Only finished games are tested** (owner decision). While a game is being built, the owner plays it
and steers it a lot, so tests written then would keep changing. A game is therefore made in two
separate steps, usually in separate sessions:

| Step | When | What | It stays |
|---|---|---|---|
| **Part 1: Build** (Steps 0–11) | The owner asks for a new game | The game, its registry line and its chaos bot (the schemas skill comes before, the frontend skill after) | `local_only`: listed only for a host on localhost. **No scenario, no test row, no visual run** |
| **Part 2: Finish** (Steps 12–18) | **Only when the owner says the game is finished**, after playing it on real phones | Remove `local_only`; the `_basic` and `_crowd` scenarios, the test row, the screens rows; then the `verify-ui` skill | Tested from then on |

**Part 1 is done** for a new minigame `{key}` (snake_case, e.g. `number_hunt`) when all of these
exist and pass:

| # | What | Where |
|---|------|-------|
| 1 | The game class (`.h` + `.cpp`, more files if needed) | `backend/src/minigames/{key}/` |
| 2 | One registry line with `.local_only = true`, plus its `#include` | `backend/src/minigames/minigame_registry.cpp` |
| 3 | A chaos bot case (random valid phone input) | `scripts/chaos-client/bots.mts` |
| 4 | Configure + build + `./build/Tests` green, `npm run chaos -- --game {key}` reaches the leaderboard | — |

`npm run check:minigames` checks 1–2 against the folder names, and also wants the frontend views. Its
errors about missing `frontend/src/components/{camelName}/HostView.vue`/`PlayerView.vue` are
**expected** until the `create-minigame-frontend` skill has run.

**Tests ask for the scenarios and the row only once a game is finished:**
- `scenario-test` fails for an entry **without** `local_only` that lacks its `_basic` or `_crowd`
  scenario;
- `minigame-idle-test` fails for one that lacks its test row.

A `local_only` game needs neither. Unscrambled's scenario and row predate this rule; they stay while
they pass.

# Part 1 — Build the game

## Step 0 — Design questions

Settle these before writing code. Ask the user about anything the request leaves open; don't guess
the game design.

1. **Rounds?** One continuous run, or rounds with a result screen between them? For rounds:
   - a **fixed** count (how many?), or **elimination** (until ≤ 1 player is left)?
   - what scores a round, and what decides the final ranking?
2. **Phases inside a round** (e.g. show → shuffle → guess)? How long is each, and which one ends the
   round?
3. **Secrets:** what must players not know yet?
   - **A secret length:** if the length of a phase gives the answer away (a random wait before "go",
     a secret end time, a random crash point), that phase uses a **hidden** countdown.
   - **A secret value:** a value drawn early (the signal that will show, the cup with the ball) is
     never sent before its reveal. Send a neutral value (`NONE`, -1) until then: everything in a
     payload reaches the phones, even fields no view renders.
4. **The input:** what does a phone send? Is it one final answer per round ("submitted"), or a
   continuous stream (a joystick, taps)? Does the round end early once everyone has answered?
5. **The tick:** 100 ms by default. Use 33 or 50 ms for physics, joysticks and smooth movement. The
   tick is fixed for the game's whole life.
6. **Players:** the min/max player count; teams?
7. **Screens:** what does the host screen show, and what does each phone show, in each phase? What
   goes on the round result and on the final result?
8. **Durations:** the round result (5 s default) and the final result (5 s default).
9. **A new game is always `local_only = true`** in the registry while it's being built: it's listed
   only for a host on localhost, and the chaos client (which connects through `localhost`) still
   plays it. The flag comes off in Part 2, and only when the owner says the game is finished.

The schemas follow from 4 and 7. Create them first with the `create-minigame-schemas` skill.

## Step 1 — Choose the base class

| The game… | Derive from | Config (in the constructor) |
|---|---|---|
| plays a fixed number of rounds, with a result screen between them | `RoundMiniGame<Player>` | `max_rounds = N` |
| plays rounds until at most 1 player is left | `RoundMiniGame<Player>` | `elimination = true`. Leave `max_rounds` 0 for no cap, or set N to also stop after N rounds (the survivors then share first place; the wire's `max_rounds` then says N, so the frontend shows "round X of N" even if the game ends sooner) |
| has sub-phases inside a round that use the countdown (show → guess) | `RoundMiniGame<Player>` | also `end_round_on_timeout = false`, and call `end_round()` yourself when the last sub-phase ends |
| has rounds without a "final answer" (e.g. a match that ends on a score) | `RoundMiniGame<Player>` | also `end_round_when_all_submitted = false` |
| is one continuous run (a race, a physics run, a stock graph, a counting window) | `MiniGame` | — |
| runs its own structure that isn't a round loop (a bracket of concurrent matches) | `MiniGame` | — |

**Rule of thumb:** if the game has "round X of N", or a round result screen, use `RoundMiniGame`.
Never hand-roll a round counter or a round-result wait inside a `MiniGame`. The template already
handles the all-submitted early end, the round-result countdown, the round number on every frame,
elimination, resumes and removed players.

Then read **one reference game in full** (`.h` and `.cpp`), the one closest to your shape:

| Reference | Shape |
|---|---|
| `right_on_time` | **The simplest round game:** fixed 3 rounds, one play phase per round with a hidden countdown, a host-only round result |
| `unscrambled` | Fixed 4 rounds, a public 20 s countdown, all-submitted ends the round |
| `launch_party` | Fixed 2 rounds with **sub-phases** (LIGHTS public → WAIT hidden → GREEN), `end_round_on_timeout = false`, `client_resumed` |
| `shell_shuffle` | **Elimination** with sub-phases (REVEAL → SHUFFLE → GUESS), a 50 ms tick |
| `memory_mixer` | Elimination, a custom `getMinigameResult` (a tie order within placements) |
| `teambased_pong` | Elimination, Box2D, teams redrawn between rounds, a `clients_changed` override, `end_round_when_all_submitted = false` |
| `business_bailout` | **The shortest `MiniGame`:** a hidden countdown, a players snapshot, `rank_by` |
| `crazy_counting` | `MiniGame` with a public 30 s countdown, entities, a `clients_changed` that erases |
| `highway_hustle` | `MiniGame` with a map class, joystick input, a 33 ms tick, `end_game(1 SECONDS)` |
| `marble_mania` | `MiniGame` with Box2D, a 50 ms tick, `end_game(2 SECONDS)`, `on_pause_changed`, `client_resumed` |
| `rps_bracket` | `MiniGame`: concurrent bracket matches (not a round loop), a 500 ms tick |

No exact match? Combine two. For example, elimination with a hidden random wait takes its elimination
from `shell_shuffle` and its sub-phases from `launch_party`.

## Step 2 — Prerequisites

1. The schemas exist in `schemes/minigamedata/{GameName}/` (the `create-minigame-schemas` skill) and
   are built: `npm run build:macos` (or `build:nix`/`build:windows`) at the repo root.
2. In `backend/src/flatbuffer/messageClass_generated.h`, find the exact generated names for each
   payload table `{X}Payload`:
   - `Create{X}Payload(builder, ...)`: its fields are positional, in schema order;
   - `GameStateType_{X}`: the type, with `Payload` stripped;
   - `payload->gamestatepayload_as_{X}Payload()`: the typed accessor.

   Never hardcode an enum's integer value: it depends on filesystem order.

## Step 3 — Read the infrastructure first

Read these in full; they are short:
- `backend/src/minigames/minigame.h` and `minigame.cpp`: the stages, the hooks, `end_game`, `send<T>`
- `backend/src/minigames/round_minigame.h`, for a round game: `RoundPlayer`, the config, the hooks,
  the helpers and the round loop
- `backend/src/util/countdown.h`: `start` / `start_hidden` / `stop`
- `backend/src/util/ranking.h` (`rank_by`), `backend/src/util/random.h` (`pp::`) and
  `backend/src/util/client_order.h` (`ClientIdLess`)
- `backend/src/minigames/minigame_registry.cpp`

A public accessor a scenario bot could read for the answer (`current_target()`,
`correct_guess()`) is cheap to add now; the scenarios themselves come in Part 2.

## Step 4 — Files and naming

- **Folder:** `backend/src/minigames/{key}/`. The folder name **is** the registry key and the
  settings key.
- **Files:** `{key}_mini_game.h/.cpp` (the majority form; a few old games use `_minigame`). Add
  `{key}_player.h`, `{key}_map.h/.cpp` and so on only when the game is big enough to need them.
- **Class:** `{GameName}_MiniGame`. Three old games use `_Minigame`; don't copy that.
- **Header guards:** `#ifndef PEOPLEPARTY_BACKEND_{KEY}_MINI_GAME_H`, never `#pragma once`.
- **Includes:**
  - the header includes `"../minigame.h"` or `"../round_minigame.h"`;
  - the `.cpp` includes its header, `"../../game.h"` (which makes `Client`, `Party` and `Game`
    complete) and the utils it uses (`"../../util/random.h"`, `"../../util/ranking.h"`).
  - Use `Client` fields (`->name`, `->client_id`) only in the `.cpp`: in the header, `Client` is just
    forward-declared.
- **`get_camel_case_name()`:** must return `camelCase({key})` exactly (`number_hunt` →
  `"numberHunt"`). It is also the frontend folder name, and `check:minigames` verifies it.
- **Style:** 4-space indent. Braces are Allman in function bodies, and constructors are often K&R.
  Methods and members are `snake_case`. Time values use the macros: `7 SECONDS`, `500 MILLISECONDS`,
  never `7000`. The file starts with `// Created by {author} on {date}.`, where {author} is the user's name or
  handle, or `PeopleParty` if you don't know it.

## Step 5A — A `MiniGame` (no rounds)

```cpp
// {key}_mini_game.h
#ifndef PEOPLEPARTY_BACKEND_{KEY}_MINI_GAME_H
#define PEOPLEPARTY_BACKEND_{KEY}_MINI_GAME_H

#include <map>
#include <vector>
#include "../minigame.h"
#include "../../util/client_order.h"

class {GameName}_MiniGame : public MiniGame {
public:
    {GameName}_MiniGame(Game* game);

    std::vector<std::pair<Client*, int>> getMinigameResult() override;
    void clients_changed(int client_id, bool joined) override;   // pure in GameState: required
    std::string get_display_name() override { return "Game Name"; }
    std::string get_camel_case_name() override { return "{camelName}"; }
    std::string get_description() override { return "One line shown on the intro screen."; }

protected:
    void on_start() override;
    void on_tick(int dt) override;
    void send_results() override;
    void process_input(const MiniGamePayloadType* payload, Client* from) override;

private:
    std::vector<Client*> players;                    // snapshot at on_start (hides MiniGame::players())
    std::map<Client*, int, ClientIdLess> scores;     // a Client*-keyed map ALWAYS takes ClientIdLess
    int elapsed = 0;
    void send_host_update();
};

#endif //PEOPLEPARTY_BACKEND_{KEY}_MINI_GAME_H
```

```cpp
// {key}_mini_game.cpp
{GameName}_MiniGame::{GameName}_MiniGame(Game* game) : MiniGame(game, 100 MILLISECONDS) {
    result_duration = 5 SECONDS;          // optional; introduction_duration (7 s) too
    // Draw the game's randomness here (or in on_start), always in the same order: pp::random_int(...)
}

void {GameName}_MiniGame::on_start() {
    // PLAYING starts; the countdown is stopped on entry
    players = MiniGame::players();        // the non-host clients now: late joiners don't play
    for (Client* client : players) scores[client] = 0;
    countdown.start(30 SECONDS);          // a public timer, or start_hidden(...) for a secret length
}

void {GameName}_MiniGame::on_tick(int dt) {
    elapsed += dt;
    // ... game logic ...
    send_host_update();
    if (countdown.expired()) {
        end_game();                       // or end_game(1 SECONDS) to keep the last frame up
        return;                           // nothing after end_game
    }
}

void {GameName}_MiniGame::process_input(const MiniGamePayloadType* payload, Client* from) {
    // Only reached while PLAYING. `from` may be the host or a late joiner: look it up, never insert.
    if (payload->gamestatetype() != GameStateType_{GameName}PlayerInput) return;
    auto input = payload->gamestatepayload_as_{GameName}PlayerInputPayload();
    auto it = scores.find(from);
    if (input == nullptr || it == scores.end()) return;
    // ... apply the input ...
}

std::vector<std::pair<Client*, int>> {GameName}_MiniGame::getMinigameResult() {
    // Best first; a strict weak ordering (never true for equal items); ties share a placement ("1224")
    return rank_by(players, [](Client* c) { return c; },
                   [this](Client* a, Client* b) { return scores.at(a) > scores.at(b); });
}

void {GameName}_MiniGame::clients_changed(int client_id, bool joined) {
    // A player removed after its reconnect grace. The Client* stays valid until the party ends, so
    // an empty body is memory-safe. Erase the player when the game waits for "everyone", so a gone
    // player can't hold it up (see crazy_counting).
}
```

**The stages:** the base runs them; you only call `end_game()`.
- **INTRODUCTION:** the base sends the intro at once and every 500 ms, for `introduction_duration`.
- **PLAYING:** `on_start()` runs once, then `on_tick(dt)` every tick. Input arrives only in this stage.
- **ENDING:** only with `end_game(linger)`. The last frame stays on screen; no ticks, no input.
- **RESULT:** `send_results()` runs once, and again for a resumed client. `finished()` follows after
  `result_duration`.

`end_game()` acts only in PLAYING, so a repeated call is harmless. It may be called from `on_start`
(e.g. too few players), `on_tick` or `process_input`.

## Step 5B — A `RoundMiniGame<Player>`

```cpp
// {key}_mini_game.h
#include <array>
#include "../round_minigame.h"

struct {GameName}_Player : RoundPlayer {
    using RoundPlayer::RoundPlayer;   // no default constructor, so `players[...]` can't insert
    std::array<int, 3> round_scores{};
    int total = 0;
    int guess = -1;                   // this round's answer; reset in on_round_start
};

class {GameName}_MiniGame : public RoundMiniGame<{GameName}_Player> {
public:
    {GameName}_MiniGame(Game* game);
    std::string get_display_name() override { return "Game Name"; }
    std::string get_camel_case_name() override { return "{camelName}"; }
    std::string get_description() override { return "One line shown on the intro screen."; }
    // For the dev scenarios: the answer a bot reads (Step 13)
    int current_secret() const;
protected:
    void on_round_start(int round) override;
    void on_round_tick(int dt) override;                 // optional
    void process_round_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_round_end(int round) override;
    void send_round_result() override;
    void send_results() override;                        // the final result screen (MiniGame)
    bool ranks_before(const {GameName}_Player& a, const {GameName}_Player& b) const override;
private:
    std::vector<int> secrets;             // one per round, drawn in the constructor
    void send_play_state();
};
```

```cpp
// {key}_mini_game.cpp
{GameName}_MiniGame::{GameName}_MiniGame(Game* game) : RoundMiniGame(game, 100 MILLISECONDS) {
    max_rounds = 3;                       // or: elimination = true;
    round_result_duration = 5 SECONDS;
    result_duration = 5 SECONDS;
    // end_round_when_all_submitted = true (default): the round ends once every active player submit()ted
    // end_round_on_timeout = true (default): the round ends when `countdown` expires
    for (int r = 0; r < max_rounds; r++) secrets.push_back(pp::random_int(1, 100));  // a fixed draw order
}

int {GameName}_MiniGame::current_secret() const {
    return current_round >= 1 && current_round <= (int)secrets.size() ? secrets[current_round - 1] : 0;
}

void {GameName}_MiniGame::on_round_start(int round) {
    // ++current_round already happened, `submitted` is reset, and the countdown is stopped
    for (auto& [id, player] : players) player.guess = -1;
    // Draw this round's randomness here, always in the same order
    countdown.start(15 SECONDS);          // the round's timer: start, start_hidden, or none
    send_play_state();                    // may send
}

void {GameName}_MiniGame::on_round_tick(int dt) {
    // Gameplay and per-tick sends. The template checks all-submitted / timeout after this.
    send_play_state();
}

void {GameName}_MiniGame::process_round_input(const MiniGamePayloadType* payload, Client* from) {
    // Only during a round's PLAYING, never during its result
    if (payload->gamestatetype() != GameStateType_{GameName}PlayerInput) return;
    auto input = payload->gamestatepayload_as_{GameName}PlayerInputPayload();
    {GameName}_Player* player = find_player(from);    // nullptr for the host / a late joiner / a removed player
    if (input == nullptr || player == nullptr || player->eliminated || player->submitted) return;  // first answer wins
    player->guess = input->guess();
    submit(*player);
}

void {GameName}_MiniGame::on_round_end(int round) {
    // Score the round (also those who never submitted), eliminate() in elimination games
    for (auto& [id, player] : players) {
        player.round_scores[round - 1] = player.submitted ? std::abs(player.guess - secrets[round - 1]) : 100;
        player.total += player.round_scores[round - 1];
    }
}

void {GameName}_MiniGame::send_round_result() { /* this round's outcome; sent at ROUND_RESULT start and on a resume */ }
void {GameName}_MiniGame::send_results()      { /* the final ranking: getMinigameResult() + find_player(client) */ }

bool {GameName}_MiniGame::ranks_before(const {GameName}_Player& a, const {GameName}_Player& b) const {
    return a.total < b.total;             // strict (lowest total first): equal totals share a placement
}
```

**The round loop**, which the template owns:
- **Round start:** `++current_round`, `submitted` reset for active players, countdown stopped, then
  `on_round_start(round)`. `on_round_tick` doesn't run on the tick a round starts.
- **During a round:** `on_round_tick(dt)` every tick. After it, the round ends when every active
  player has submitted (`end_round_when_all_submitted`), or when the countdown has expired
  (`end_round_on_timeout`).
- **`end_round()`:** calls `on_round_end(round)`, starts `round_result_duration` on the countdown, and
  calls `send_round_result()`. Input is dropped during the round result.
- **When the round result expires:** `end_game()` if this was the last round (`max_rounds` reached,
  or `elimination` with ≤ 1 active player); otherwise the next round starts. The last round's result
  is always shown before the final result.

**What the template gives you, and what to keep in mind:**
- `players` is `std::map<int, Player>`, keyed by `client_id`. It is filled with every non-host client
  at PLAYING start, and a removed player is erased (the template's `clients_changed`). The member
  **hides** `MiniGame::players()`: write `MiniGame::players()` if you ever need the live list.
- `on_start`, `on_tick` and `process_input` are **final**. Setup that needs the players goes in
  `on_round_start` (`if (round == 1)`). Setup that doesn't goes in the constructor.
- **Helpers:**
  - `find_player(client)`: never inserts;
  - `submit(player)`;
  - `eliminate(player)`: sets `eliminated` and `eliminated_in_round`;
  - `active_player_count()`, `all_active_submitted()`, `is_last_round()`, `player_list()`;
  - `is_host_or_player(client)`: the usual send filter;
  - `current_round` (1-based) and `round_stage`.
- `getMinigameResult()` defaults to `rank_by(player_list(), ranks_before)`. Override it only for a
  tie order within placements (`memory_mixer`).
- **Elimination ranking:** later elimination places better. Survivors come first:
  `ra = a.eliminated ? a.eliminated_in_round : INT_MAX; return ra > rb;` (`shell_shuffle`).
  - If every remaining player goes out in the same round, the game ends there (≤ 1 active), and they
    share a placement: they have the same `eliminated_in_round`.
  - The design decides whether that's fine, or whether such a round should eliminate nobody. In the
    second case, don't call `eliminate()` in `on_round_end` when it would empty the game.
- Overriding `clients_changed` or `client_resumed`? Call the base first: `RoundMiniGame::clients_changed(...)`.
- `round` and `max_rounds` go out on **every** frame automatically, through the wrapper (Step 6).

### Sub-phases inside a round

Use these when a round has several timed parts (show → guess, lights → wait → go). Set
`end_round_on_timeout = false`: the sub-phases share the one countdown, so its expiry must not end
the round by itself. Then:

```cpp
enum class {GameName}_Phase : std::uint8_t { HINT, GUESS };   // mirror the schema enum if the frontend needs it

void {GameName}_MiniGame::on_round_start(int round) {
    phase = {GameName}_Phase::HINT;
    countdown.start(3 SECONDS);
    send_play_state();
}

void {GameName}_MiniGame::on_round_tick(int dt) {
    if (phase == {GameName}_Phase::HINT && countdown.expired()) {
        phase = {GameName}_Phase::GUESS;
        countdown.start(15 SECONDS);      // start the next phase's timer BEFORE the send, so the frame carries it
    } else if (phase == {GameName}_Phase::GUESS && countdown.expired()) {
        end_round();
        return;                           // nothing after end_round
    }
    send_play_state();
}
```

- `process_round_input` must check the sub-phase and decide what an input means in each one.
  - **Usually:** ignore input outside the answering phase (`shell_shuffle` ignores taps before GUESS).
  - **In a reaction game:** an early press is real input (a false start). Record it as the player's
    answer for the round and `submit()` it (`launch_party`).
- **With `end_round_when_all_submitted = true`:**
  - If only the answering phase accepts answers, it only cuts that phase short.
  - If earlier phases accept answers too (false starts), the round ends in whatever phase the last
    player answered. `on_round_end` and `send_round_result` must then handle a phase that never came:
    no signal was shown, so send a neutral value.
- A phase without a timer (an animation that ends when it ends) calls `countdown.stop()`; it then
  reports no time.

## Step 6 — Time, countdown and sending

**Time:**
- There are no timer objects. Count time in `on_tick`/`on_round_tick` with `dt`, or read `countdown`.
  `Game` ticks the countdown right before each tick, and pausing stops both.
- `countdown` is the state's **one public timer**. Every frame the game sends carries its time-left
  (`Message.timer`):
  - `countdown.start(ms)`: public;
  - `countdown.start_hidden(ms)`: expires normally but reports -1. **Use it for any phase whose
    length gives the answer away.**
  - `countdown.stop()`: no timer.
- `countdown.remaining()` is for game logic only.
- **A payload's own `time_left` field follows the same rule:** send -1 in a hidden phase, and never put
  a hidden length or end time in any field.
- **Timestamps** (reaction times, "submitted at") come from `game->clock_ms()`, never
  `std::chrono`/`time()`. In a scenario it is the virtual clock, which makes the game replayable.
- **Never** sleep, busy-wait or start a `std::thread`. Everything runs on the one event-loop thread:
  sends, input and the ticks of every party on the server. Debug builds assert this.

**Sending:** `send<T>(filter, builder, payload)` wraps the payload in `MiniGamePayloadType`. The union
tag and the `GameStateType` come from `T`, so they can't mismatch. The wrapper carries the
camel-case name and `round_number()`/`max_round_count()`; the frontend reads `data.round()` and
`data.maxRounds()`. **Never** call `CreateMiniGamePayloadType` yourself, and never hardcode the name
string.

```cpp
void {GameName}_MiniGame::send_host_update() {
    flatbuffers::FlatBufferBuilder builder;
    // 1. Strings and vectors FIRST: they can't be created while a table is being built
    std::vector<flatbuffers::Offset<flatbuffers::String>> names;
    for (auto& [id, player] : players) names.push_back(builder.CreateString(player.client->name));
    auto names_vector = builder.CreateVector(names);
    // 2. Then the table, then send it
    auto payload = Create{GameName}HostPayload(builder, countdown.public_time_left(), names_vector);
    send([this](Client* c) { return c == host(); }, builder, payload);
}
```

| Audience | Filter |
|---|---|
| The host screen | `[this](Client* c) { return c == host(); }` |
| One player | `[client](Client* c) { return c == client; }` (capture the `Client*`) |
| The host and every player of a round game (not late joiners) | `[this](Client* c) { return is_host_or_player(c); }` |
| The host and a `MiniGame`'s snapshot | `[&](Client* c) { return c->isHost \|\| std::find(players.begin(), players.end(), c) != players.end(); }` |
| Everyone in the party | `[](Client*) { return true; }` |

- Get the host with `host()` at the point of use. **Never cache it**: it can change between queueing
  and playing.
- Names: pass `client->name` as it is: the plain UTF-8 name the player typed (the join handler
  decodes and checks it, `util/player_name.h`).
- The base sends the intro screen itself, so never send one yourself.
- A resumed phone receives the intro or the result screen again automatically, and a round game's
  round result too. If your game sends one-shot state that a reloaded phone needs (it isn't resent
  every tick), override `client_resumed(Client*)`, call the base first, and resend it to that client
  (`launch_party`, `marble_mania`).
- Extra work on pause or resume, e.g. resending static data: `on_pause_changed(bool)`
  (`marble_mania`). Pausing itself needs nothing.

## Step 7 — Rules (each one has bitten this codebase)

- **Randomness only through `pp::`** (`util/random.h`): `pp::random_int(lo, hi)`,
  `pp::random_unit()`, `pp::random_float(lo, hi)`, `pp::random_normal(m, s)`,
  `pp::shuffle(first, last)`.
  - Never use `std::rand`, `std::random_device`, any `std::*_distribution`, `std::shuffle` or
    `std::sample`. Their output differs between libc++ (macOS) and libstdc++ (the Docker image), so a
    seed wouldn't replay the same game.
  - Draw in a **fixed order**: in the constructor, `on_start` or `on_round_start`, never depending on
    input timing. Scenarios replay a game from its seed.
- **Time only through `game->clock_ms()`** and `dt`.
- **A map or set keyed by `Client*` takes `ClientIdLess`**: `std::map<Client*, T, ClientIdLess>`.
  Pointer order is heap-address order, which changes between runs. Better still, key by `client_id`
  (an `int`), as `RoundMiniGame` does.
- **Look players up, never insert them.** Use `find` / `find_player`. Never write `players[from]` (it
  inserts the host or a late joiner) or `client_repository[id]` (it inserts a phantom client).
- **A removed player** (its reconnect grace ran out) reaches the game as `clients_changed(id, false)`.
  Its `Client*` stays valid until the party ends, so a held pointer never dangles. The leaderboard
  ignores it.
- **`return` right after `end_game()` / `end_round()`**: the stage has changed, so don't run the rest
  of the hook.
- **Keep `getMinigameResult()` free of side effects.** `send_results()` usually calls it, and `Game`
  calls it once more after the result screen. Only `rps_bracket`'s is destructive, and that's a
  known exception.
- **One answer per round:** check `player->submitted` (or your own flag) before applying an answer,
  so a duplicate or late tap can't overwrite the first.
- **Memory:** raw pointers, and `new` only for owned objects (a map, entities), each `delete`d in the
  destructor. No smart pointers (`marble_mania_map` is the one legacy exception).
- **No exceptions:** use early returns on null. Logging is `std::cout << ... << std::endl;`, and keep
  it sparse.
- **Time macros:** `5 SECONDS`, `500 MILLISECONDS` (`util/defines.h`).

## Step 8 — Box2D (only if the game needs physics)

Only `marble_mania` and `teambased_pong` use Box2D. Follow their patterns:
- a `PHYSICS_SCALE` constant with world↔physics conversion helpers;
- a `b2World*` owned by a map class and deleted in its destructor;
- `world->Step(dt / 1000.0f, velocity_iterations, position_iterations)` from `on_tick`;
- a `b2ContactListener` subclass for collisions (`PongContactListener`);
- `bodyDef.bullet = true` for fast objects.

Box2D game outcomes aren't identical across platforms, so its scenarios set `physics = true` when
the game is finished (Step 13).

## Step 9 — Register the minigame

Add one line to `backend/src/minigames/minigame_registry.cpp`, in alphabetical order by key, plus the
header include at the top. That file is the only one that includes minigame headers.

```cpp
#include "{key}/{key}_mini_game.h"
...
        // a new game: listed only for a host on localhost until the owner calls it finished (Step 12)
        {.key = "{key}", .local_only = true, .create = make<{GameName}_MiniGame>},
        // with player limits (defaults: min 1, max -1 = no limit; counts exclude the host):
        {.key = "{key}", .min_players = 2, .max_players = 12, .local_only = true, .create = make<{GameName}_MiniGame>},
```

- The `key` is the **snake_case folder name**, not the camelCase name.
- Designated initializers must keep the field order: `key`, `min_players`, `max_players`,
  `local_only`, `create`.
- Player limits live only here, never in the constructor. They reach the host's settings screen
  through `FBMiniGameSetting`.
- A queued game is constructed only when it's its turn and its limits fit the party. A skipped game
  is never built.
- Nothing else registers a game: `game.cpp`, `game.h` and `main.cpp` don't mention minigames.

## Step 10 — Chaos bot

`scripts/chaos-client/bots.mts` answers each phone payload with random **valid** input; the sanitizer
sweeps use it.
- Import your player payload and input payload from `../../frontend/src/flatbuffers/messageClass.js`.
- Add a `case GameStateType.{GameName}Player:` to `onMiniGame`. Read the payload with
  `mg.gamestatepayload(new {GameName}PlayerPayload())`.
- Send with `this.once(key, delayMs, GameStateType.{GameName}PlayerInput, (b) => {GameName}PlayerInputPayload.create{GameName}PlayerInputPayload(b, ...))`.
  Use one key per round, e.g. `` `nh-${mg.round()}` ``. For streams, use `this.input(...)` with
  `this.throttled(ms)`.
- Use `this.between(min, max)`, `this.int(n)` and `this.chance(p)` for randomness. Skip sending when
  the payload says the player is eliminated or has already answered.

Run it against a running backend:
```bash
cd backend && ./build/PeopleParty-Backend          # terminal 1
npm run chaos -- --game {key} --players 4 --loops 2  # terminal 2, repo root
```
The sanitizer sweep (`scripts/chaos-client/sanitizer-run.sh`) picks up every registered game by
itself.

## Step 11 — Build checklist and handover

**A smoke test, optional and never committed:** the idle and removed-player runs can play a game
that has no row.
1. Add `{.key = "{key}"},` to `tests/minigame-test-cases.h` locally.
2. Run `cmake -S . -B build && cmake --build build && ./build/Tests -tc="Idle minigame,Removed player" -sc={key}`.
3. Take the row out again before the session ends.

The chaos client needs no row.

**Checklist:**
- [ ] The base class matches the design: `RoundMiniGame` for anything with rounds; the config is set
      in the constructor.
- [ ] Every hidden phase uses `countdown.start_hidden`, and no payload field leaks its length or a
      secret value before its reveal.
- [ ] There's no timer object, thread, sleep, `std::rand`/`std::shuffle`/distribution or
      `std::chrono` in the game.
- [ ] Every `Client*`-keyed map has `ClientIdLess`; there's no `players[from]` and no
      `client_repository[...]`.
- [ ] Every send goes through `send<T>`, and strings and vectors are built before their table.
- [ ] `clients_changed` is implemented for a `MiniGame`; an override in a round game calls the base.
- [ ] The registry line and include are in, alphabetical, with a snake_case key and
      `.local_only = true`; the bounds are only there.
- [ ] **No** scenario and **no** test row for the game (they come in Part 2).
- [ ] The chaos bot case is in `bots.mts`.
- [ ] `cmake -S . -B build && cmake --build build && ./build/Tests` is green.
- [ ] `npm run chaos -- --game {key}` reaches the leaderboard.
- [ ] `npm run check:minigames` shows no backend errors. Missing frontend views are expected until
      the frontend skill runs.

Then hand over to the `create-minigame-frontend` skill. Tell it:
- the camelCase name;
- the payloads each screen receives, and when;
- which phases have a public timer, and which values stay neutral until their reveal;
- that the game reads the wrapper's `round`/`max_rounds`, if it's a round game.

The frontend step also adds the logo `frontend/public/assets/games/{camelName}/{camelName}Logo.svg`
(`check:minigames` warns until it exists).

**The game stays `local_only`.** The owner plays it on a real host screen with phones and steers it.
Part 2 starts only when the owner says it's finished.

---

# Part 2 — Finish the game

Do this **only when the owner says the game is finished.** Do the steps in order, in one session.

**What they write:**
- the game's regression baseline: the scenarios and the idle and removed-player rows;
- its many-player checks: the crowd scenario and the 32-player stress runs;
- the input to the visual suite: the scenarios' recorded frames are its fixtures.

**Before you start, read:**
- `docs/ui-requirements.md` §2–§5;
- `docs/known-bugs.md`;
- `backend/src/dev/scenario.h`;
- the scenarios of your reference game in `backend/src/dev/scenarios/`.

## Step 12 — Remove `local_only`

Delete `.local_only = true` from the registry line.

**What that switches on:**
- the game is listed for every host;
- `Tests` now demands its two scenarios and its test row, and fails until Steps 13–15 are in;
- the visual suite replays it.

## Step 13 — The basic scenario

A scenario is scripted bots inside the backend playing your game from a fixed seed, with timed
inputs and expected placements. It is the game's regression test. It runs headless in `Tests` and
live in a dev backend.

1. Create `backend/src/dev/scenarios/{key}.cpp`:

```cpp
#include "scenarios.h"

#include "../../minigames/{key}/{key}_mini_game.h"

namespace {key} {

// One input helper per kind of phone message. A helper may read the running game through a public
// accessor, to answer correctly whatever the seed.
BuildPayload guess(int offset) {
    return build_payload<{GameName}PlayerInputPayload>([offset](flatbuffers::FlatBufferBuilder& b, const ScenarioContext& ctx) {
        auto& game = static_cast<{GameName}_MiniGame&>(ctx.minigame);
        return Create{GameName}PlayerInputPayload(b, game.current_secret() + offset);
    });
}

}  // namespace {key}

// Say in a comment what the script does and why it gives the expected order.
Scenario {key}_basic() {
    Scenario s;
    s.name = "{key}_basic";
    s.game = "{key}";
    s.seed = 2026;
    s.any_seed = true;                 // only if the order holds for every seed (inputs read the answer)
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    for (int round : {1, 2, 3}) {
        // .round = N: `at` ms after round N starts; .round = 0: after PLAYING starts
        s.inputs.push_back({.player = 0, .round = round, .at = 4000, .build = {key}::guess(0)});
        s.inputs.push_back({.player = 1, .round = round, .at = 4000, .build = {key}::guess(5)});
        s.inputs.push_back({.player = 2, .round = round, .at = 4000, .build = {key}::guess(20)});
        // Dan never answers
    }
    s.expected_placements = {{"Ann", 1}, {"Bob", 2}, {"Cat", 3}, {"Dan", 4}};
    return s;
}
```

2. Declare `Scenario {key}_basic();` in `backend/src/dev/scenarios/scenarios.h`, and add
   `{key}_basic(),` to the table in `scenarios.cpp`. Both lists are alphabetical.
3. **The names:**
   - `s.players` are the names as a person types them; the expected placements use the same plain
     names.
   - The director gives each bot its plain name, the form a real join stores after decoding its URL.
4. **The rules for inputs:**
   - **What fails the test:**
     - an input that falls due while the **minigame stage** isn't PLAYING (the intro, a linger or the
       result screen);
     - an input that's never sent, e.g. one anchored to a round that's never played. In an
       elimination game, script exactly the rounds your eliminations produce.
   - **What doesn't:** an input that lands in a round's **result** is dropped by the template without
     a report. So time each input inside the sub-phase that accepts it, and check the trace.
   - **Anchoring:** in round games, anchor inputs to their round (`.round = N`), so a round that ends
     early doesn't shift later ones.
   - **Delivery:** an input due at time t is delivered before the tick whose step covers t. The game
     it reads (through `ctx`) is the state after the previous tick.
   - **Joystick games** use the helpers `joystick(x, y)`, `joystick_start()` and `joystick_stop()`.
   - **Accessors:** a game whose answer a bot must read needs a public accessor (`current_target()`,
     `correct_guess()`, `get_ball_position_index()`, …).
   - **`.times`:** `.times = [](const ScenarioContext& ctx) { return n; }` sends an input n times back
     to back. It runs when the input falls due and may read the game, and **returning 0 sends
     nothing**. The input still counts as sent, and the trace shows `x0`.
   - **A window that moves with the seed** (a random wait before the answer phase): no fixed `at`
     falls inside it for every seed. Add a grid of tries across the possible window instead (e.g.
     every 1 s from +3 s to +8 s for a 3 s phase starting at +2–5 s). Each try gets a `.times` that
     returns 1 only while the wanted phase shows and the bot hasn't answered yet. That keeps the
     scenario `any_seed`:
     ```cpp
     auto when_showing = [](int round) {
         return [round](const ScenarioContext& ctx) {
             auto& game = static_cast<{GameName}_MiniGame&>(ctx.minigame);
             return game.round_number() == round && game.answer_phase_open() && !game.has_answered(&ctx.bot) ? 1 : 0;
         };
     };
     for (int at = 3000; at <= 8000; at += 1000)
         s.inputs.push_back({.player = 0, .round = 1, .at = at, .build = {key}::press(), .times = when_showing(1)});
     ```
   - **The visual suite** checks a player's playing screen just before that player's first input in
     round 1 and the last round (`…/before-input`): the screen with its controls. That needs a
     playing frame before the input, so don't time a first input at the very start of a round
     (`.at = 0`). A missed one is listed under "Screens without a checkpoint" in the report.
5. **Record and check:**
   ```bash
   cd backend && cmake -S . -B build && cmake --build build --target Tests
   PP_SCENARIO_PRINT=1 ./build/Tests -tc=Scenarios -sc={key}_basic
   ```
   This prints the actual placements (paste-ready), an input trace and the playability stats (Step
   14). **Check that they are what the script intends before pasting them.**
   - If the game isn't `any_seed`, note "Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)"
     above the line.
   - Box2D games set `s.physics = true`: their placements are checked only on macOS arm64, where they
     were recorded.
6. **Watch it live:**
   - run `PP_SCENARIO={key}_basic ./build/PeopleParty-Backend` from `backend/`;
   - run `npm run dev` in `frontend/` and open the host page;
   - press Start. The real host views play the script, and Start again replays it identically.

## Step 14 — The crowd scenario

`{key}_crowd` plays the crowd roster of `docs/ui-requirements.md` §2: 16 names covering the worst
cases the name policy allows (16 `W`s, 16 emoji, accents, CJK, right-to-left, an apostrophe). It's
the many-player regression test, and the fixture on which the screens must still look good.

**Its rules:**
- **The players** are `crowd_players(16)`, or `crowd_players(max_players)` when the registry's
  maximum is lower (`backend/src/dev/scenario.h`). The coverage case checks the exact list.
- **Write the inputs as loops** over players and rounds, with a comment that sorts the players into
  groups and says why the order holds. Ties are fine.
- **Spread the placements.** The visual suite replays the host plus three crowd players:
  - `p0-longest`: roster #1, `WWWWWWWWWWWWWWWW`;
  - the last place;
  - the middle placement.

  So make the last place and the middle real, distinct outcomes. In an elimination game, knock
  players out across the rounds, not all in round 1, so the middle player is someone knocked out
  mid-game.
- **The expected placements** use the plain roster names: paste them as `PP_SCENARIO_PRINT=1` prints
  them, emoji and all.

```cpp
// 16 bots, 3 rounds, each answer 1 s into its round. #1 is closest every round; #2–12 are i·100 ms
// off; #13 and #14 miss round 2 and tie; #15 and #16 never answer and tie last.
Scenario {key}_crowd() {
    Scenario s;
    s.name = "{key}_crowd";
    s.game = "{key}";
    s.seed = 2026;
    s.any_seed = true;
    s.players = crowd_players(16);
    for (int round : {1, 2, 3}) {
        for (int player = 0; player < 14; player++) {
            if (player >= 12 && round == 2) continue;
            int off = player == 0 ? 50 : player >= 12 ? 100 : 100 * player;
            s.inputs.push_back({.player = player, .round = round, .at = 1000, .build = {key}::guess(off)});
        }
    }
    s.expected_placements = {
        {"WWWWWWWWWWWWWWWW", 1}, {"🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥", 2}, /* … as printed … */ {"Lotte", 15}, {"Tim", 15},
    };
    return s;
}
```

`right_on_time_crowd` (`backend/src/dev/scenarios/right_on_time.cpp`) is a real one to copy from.
Declare it in `scenarios.h` and add it to `scenarios.cpp`.

**Record it** with `PP_SCENARIO_PRINT=1 ./build/Tests -tc=Scenarios -sc={key}_crowd`, and check the
placements and the trace as in Step 13.

**Check the playability stats it prints.** `tests/scenario-test.cpp` asserts the spec §7 budgets for
every recipient:

| Role | Largest frame | Most bytes in any 1 s |
|---|---|---|
| Host | 8 000 B | 48 000 B |
| Player | 2 000 B | 8 000 B |

The slowest tick must also stay under the state's tick interval.

**Over budget?** Send less: send a list when it changes, not every tick, and only to the clients
that show it (teambased_pong sends its team prep only when the shown second or a roster changes,
and to a resumed client). The test has no exceptions; a game that can't get under budget needs the
owner, a spec §7 line and a `docs/known-bugs.md` entry.

**Watch it** with `PP_SCENARIO={key}_crowd`: the lobby fills with the 16 roster names.

## Step 15 — The test row

1. Add a row to `backend/tests/minigame-test-cases.h`, alphabetically:
   ```cpp
   {.key = "{key}"},                                   // ends with end_game()
   {.key = "{key}", .screens = PLAYED_WITH_LINGER},    // ends with end_game(linger > 0)
   {.key = "{key}", .hidden_while_playing = true},     // the countdown is hidden throughout PLAYING
   {.key = "{key}", .players_stress = 0},              // the registry's max_players is below 32
   ```
   **What the runs check:**
   - `minigame-idle-test` plays the game start to finish with players who never send input. **The
     game must end on its own** and place every player.
   - `player-removed-test` removes a player 1 s into PLAYING.
   - Both check that nothing leaks.
   - Both run again with `players_stress` players: 32 by default, the "must work" size of spec §2.

   **A game that fails at 32:** a small fix in the game, or a `docs/known-bugs.md` entry. Never lower
   the registry's cap or `players_stress` to dodge it.
2. Build and run. CMake globs sources **at configure time**, so re-configure after adding files:
   ```bash
   cd backend
   cmake -S . -B build && cmake --build build
   ./build/Tests                                 # everything
   ./build/Tests -tc="Idle minigame,Removed player" -sc={key}*
   ```
3. Run the suite on the ASan build too: configure `build-asan` with
   `-DPP_SANITIZER=address,undefined` (see `CLAUDE.md`), then `./build-asan/Tests`. The crowd and
   stress runs are where bookkeeping bugs show.

## Step 16 — The screens that must account for every player

Some screens must show, or make reachable, every player in the party (spec §3, rule H3): the round
result, the final results, a "submitted" list, a team roster.

1. **The spec:** add the game's row to the table "Screens that must account for every player" in
   `docs/ui-requirements.md` §3. The spec says a finished game adds its row in the same session as
   its tests. Any other change to the spec needs the owner.
2. **The visual suite:** add the matching rows to `H3_SCREENS` in
   `frontend/tests/visual/screens.ts`:
   - a pattern on the screen key, `^host/minigame/{GameName}Result/r\d+$` (spec §3 gives the key
     format);
   - `rounds: 'first'` for a round screen of an elimination game;
   - the §3 table's words in `what`.

   The real keys are the folder names under `frontend/test-results/visual/sheets/` after a run. A
   pattern that matches nothing is listed in the report as "never matched".
3. **A canvas** that draws names on one of these screens needs the `data-rendered-names` and
   `data-hidden-count` hooks (spec §5). See the frontend skill's "Finishing" section.

## Step 17 — Run everything, then the visual suite

```bash
cd backend && cmake -S . -B build && cmake --build build && ./build/Tests
cmake --build build-asan && ./build-asan/Tests
cd .. && npm run check:minigames
cd frontend && npm run type-check && npm run lint:check && npm run format:check
```

Then follow the **`verify-ui` skill** with `npm run test:visual -- --game {key}`.
- **The game's own screens must pass every hard check** in `basic` and `crowd`, for every recipient.
  Fix what fails in the frontend.
- **Only a shared cause** (its fix in the app shell, the lobby or the leaderboard: that skill's
  "A shared cause") can get a ledger entry. None is left since the F phases (2026-12-21), so a
  newly finished game normally has none.

## Step 18 — Finish checklist

- [ ] `local_only` is gone from the registry line.
- [ ] `{key}_basic` and `{key}_crowd` are in `scenarios/{key}.cpp`, `scenarios.h` and
      `scenarios.cpp`.
- [ ] Their placements were checked against the script and pasted.
- [ ] The playability stats are within the §7 budgets.
- [ ] The test row is in `tests/minigame-test-cases.h`, with `players_stress` right for the
      registry's maximum.
- [ ] The §3 row is in `docs/ui-requirements.md`, and the `H3_SCREENS` rows are in `screens.ts`;
      the report lists none as "never matched".
- [ ] `./build/Tests` is green on the plain and ASan builds; `npm run check:minigames` passes.
- [ ] `verify-ui` is done: no hard failure of the game's own, and only shared-cause ledger entries.
- [ ] The game has its line under "Unreleased" → "New minigames" in `docs/changelogs.md`.
- [ ] Your report to the owner has the rubric review and any bugs added to `docs/known-bugs.md`.

## Common pitfalls

| Pitfall | What goes wrong |
|---|---|
| Writing a scenario or a test row while the game is `local_only` | The owner is still steering the game, so the tests keep changing. They're written in Part 2, once the owner calls it finished |
| Removing `local_only` without the scenarios and the row | `Tests` goes red on the coverage cases: Part 2 is one session, Steps 12–18 together |
| A crowd scenario where everyone ties, or everyone goes out in round 1 | The visual suite's last-place and middle recipients show the same screen, and the many-player screens go unchecked |
| A hand-rolled round loop in a `MiniGame` | The all-submitted end, the round-result timing, resumes and the round number on the wire are lost. Use `RoundMiniGame` |
| Sub-phases with `end_round_on_timeout = true` | The first sub-phase's expiry ends the whole round |
| Accepting answers in every sub-phase | A bot or phone answers during the HINT/REVEAL phase. Check the phase in `process_round_input` |
| `countdown.start(...)` for a secret length | The time-left goes out in every frame and gives the answer away |
| Sending a drawn value before its reveal (the upcoming signal, the target) | Phones receive it, rendered or not. Send a neutral value until the reveal |
| Starting the next phase's countdown after the send | That frame carries the old phase's timer |
| Code after `end_game()`/`end_round()` | Sends or scores after the stage has changed |
| `players[from]` / `client_repository[id]` | Inserts the host, a late joiner or a phantom client |
| A `Client*` map without `ClientIdLess` | The same seed plays a different game; the scenario replay fails |
| `std::shuffle`, `std::uniform_int_distribution`, `std::rand` | Different results on macOS and Linux; scenarios break |
| Caching `host()` in the constructor | The wrong client after the host changed |
| Forgetting `clients_changed` in a `MiniGame` | Compile error (it's pure in `GameState`), or a removed player who holds up an "everyone answered" check |
| A game that waits forever for input | `minigame-idle-test` hangs on it: every phase needs a timeout or an end |
| `cmake --build` without re-configuring | New `.cpp` files aren't compiled: link errors or a missing test |
| Hardcoding `"numberHunt"` in a payload | Use `get_camel_case_name()`; `send<T>` already does |
| A camelCase registry key | The key is the snake_case folder name; `check:minigames` catches it |
| Building the `MiniGamePayloadType` by hand | The wrong union tag, and no round fields. Always `send<T>` |
