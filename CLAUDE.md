# People Party — Claude Code Instructions

People Party is a multiplayer party game: a **C++ WebSocket backend** and a **Vue 3 + TypeScript
frontend**, built for big-screen gameplay with mobile phones as controllers. Client ↔ server
communication is binary, serialized with **FlatBuffers**.

Everything below has been checked against the current codebase. Where a convention has known
exceptions, they're named explicitly rather than glossed over — don't treat this file as a
formatter config; match the surrounding code.

## Adding a new minigame

Use the dedicated skills for this — each has the full step-by-step procedure, reference files to
read first, and pitfalls:

1. `create-minigame-schemas` — FlatBuffer `.fbs` files under `schemes/minigamedata/{GameName}/`
2. `create-minigame-backend` — C++ class under `backend/src/minigames/{game_name}/` (`MiniGame`, or
   `RoundMiniGame<Player>` for a game played in rounds), plus everything else a new game needs: the
   registry entry (`local_only` while it's being built) and a chaos bot case
3. `create-minigame-frontend` — Vue components under `frontend/src/components/{gameName}/`, built
   to the layout rules of `docs/ui-requirements.md`
4. **Finishing** — only when the owner says the game is finished (after playing it on real phones):
   `create-minigame-backend` Part 2 removes `local_only` and adds the tests (the `_basic` and
   `_crowd` scenarios, a row in `backend/tests/minigame-test-cases.h`, the spec §3 and
   `tests/visual/screens.ts` rows), then the `verify-ui` skill runs the visual suite on the game,
   and the game gets its line in `docs/changelogs.md`. Never write a game's tests while it's still
   `local_only`

Schemas must be created and built (`npm run build:macos`/`build:nix`/`build:windows`) before the
backend/frontend skills can reference the generated `GameStateType_`/`GameStateType` enum values.
`npm run check:minigames` also wants the frontend views, so after the backend step alone it reports
them missing; that's expected until step 3.

## Bugs you find

`docs/known-bugs.md` lists the known bugs that aren't fixed yet, in the backend and the frontend. A
session that finds a bug, whether through a test, a scenario, a review or just reading code, handles
it like this:

- **Small and inside the task:** fix it in the same session, with a test where one fits.
- **Anything else** (big, risky, outside the task, or it needs the owner's decision): don't fix it
  on the side. Add an entry to `docs/known-bugs.md` in the format that file describes, in order of
  harm, and name the bug in your final report to the user.
- **Never hide a bug in a test or a scenario:** no loosened check, no quiet workaround. If a script
  has to steer around a listed bug, its comment points at the entry by game and title.
- **Before working on a game or shared code,** check the list for entries about it. A fix removes
  the entry and does that entry's "When fixed" steps.
- **A screen failing a frontend visual check** isn't a `known-bugs.md` entry. In the game or shared
  code you're working on, fix it; anywhere else it goes in that suite's ledger
  (`frontend/tests/visual/known-issues.json`) with a note on its cause. The `verify-ui` skill has
  the triage rules.
- **A soft warning or a review finding** (a screen that meets the spec but could look or work
  better) isn't a bug either. On a screen your task changed, fix it unless it needs the owner's
  call; anything else goes in `docs/ui-suggestions.md`, in the format that file describes.

## The changelog

`docs/changelogs.md` collects, release by release, what players and the host notice; the owner
writes each production release's notes from it. A session adds a line under "Unreleased", in that
file's format and for players, when it:

- **finishes a minigame** (it leaves `local_only`): "New minigames". A `local_only` game is never
  listed;
- **adds or changes something a player or the host sees:** "New features" or "Changes";
- **fixes a bug that is in the latest release:** "Bug fixes". Check it against the release tag
  (`git describe --tags --abbrev=0 origin/main`, then `git show <tag>:<path>`): a bug introduced
  since that release and fixed again is left out.

One short line per item, similar fixes merged (owner: keep it uncluttered). Internal work (refactors,
tests, tooling, docs, the visual suite) gets no line of its own; work that makes the game more
reliable is covered by one "Stability improvements" line.

## Architecture

### Message flow

```
Client (Vue) → WebSocket → nginx (/confetti/) → Backend (C++) → Party → Game → GameState
```

- WebSocket endpoints: `/host` (creates a party), `/join/:room/:name` (joins an existing one) and
  `/resume/:room/:token` (re-attaches a dropped client — see Connection lifecycle below)
- Party IDs are 4-digit numeric codes, generated and validated in `party.cpp`/`websocket.cpp`
- Every message is wrapped in a FlatBuffer `Message` table with a `MessageType` enum + `Payload`
  union
- Frontend WebSocket store: `frontend/src/stores/confettiStore.ts` (legacy name — it manages all
  WS communication, not just a "confetti" feature)

### Game state machine

`Game` (`backend/src/game.h/cpp`) orchestrates three `GameState` subclasses:
1. **PartyPrep** — lobby, round/game selection
2. **MiniGame** — the active minigame. `Game::add_minigames()` queues the enabled entries of the
   minigame registry (`minigames/minigame_registry.cpp`), shuffled, then reversed if the first
   game would repeat the last one played. `next_state()` constructs a game only when it's played,
   after checking the entry's player bounds (`MiniGameRegistration::fits`); a game that doesn't fit
   is dropped unbuilt. Start with no minigame enabled is ignored (the lobby stays)
3. **Leaderboard** — score display between games

`GameState` (`backend/src/game_state.h`) declares the shared contract: `process_input(Message*,
Client*)` and `clients_changed(int, bool)` are pure; `start()` (the state became current: send its
first screen, start its countdown) and `tick(int dt)` are optional. Each state declares a fixed
`tick_interval` once, in its constructor (`GameState(game, ms)`; 0 = never ticked, as PartyPrep):
`Game::advance` ticks the current state in fixed steps (`DEFAULT_TICK_INTERVAL` 100 ms), ticking the
state's `Countdown countdown` (`util/countdown.h`) right before each `tick`. That countdown is the
state's one public timer: `Party::send_gamestate`/`send_party_prep`/`send_leaderboard` stamp its
time-left into every message (`Message.timer`, left out when stopped or `start_hidden()` — use that
for any phase whose length gives the answer away). A state ends by calling the protected
`finished()`: `Game::state_finished` decides the next state (after a minigame it also records the
placements via `getMinigameResult()`) and installs it at the next safe point — after the input,
tick or client event being handled, never on the finished state's own call stack — then deletes the
old one. Repeated calls are ignored. Two more optional hooks: `client_resumed(Client*)` (resend what
a reconnected client needs; default no-op — PartyPrep and Leaderboard override it, minigames may)
and `set_paused(bool)` (one base implementation: pause, stop ticking, broadcast; PartyPrep overrides
it to do nothing). `Game::process_input` routes every Pause message to it; the host dropping pauses
too.

`MiniGame` (`backend/src/minigames/minigame.h`) is the lifecycle every minigame shares, with no
timers of its own: INTRODUCTION (the base sends the intro at once and every 500 ms of a public
`introduction_duration` countdown, 7 s) → PLAYING (`on_start()` once, then `on_tick(dt)` every tick;
`process_input(const MiniGamePayloadType*, Client*)` only reaches the game here) → ENDING (optional,
`end_game(linger)`: the last frame stays on screen, no ticks) → RESULT (`send_results()` once — again
for a resumed client — then `finished()` after `result_duration`). A game declares its tick in its
constructor (`: MiniGame(game, 33)`; default 100 ms), calls `end_game()` and returns when it's over
(only acts in PLAYING), implements `getMinigameResult()` (called once, after the result screen) and
gets the host and players with `host()`/`players()` at the point of use — never cache the host.
Pause needs nothing (a paused state isn't ticked); `on_pause_changed(bool)` is for extra work, e.g.
MarbleMania resending its obstacles. Helpers: `send<T>(filter, builder, payload)` builds the
`MiniGamePayloadType` wrapper with the union tag and `GameStateType` derived from `T`, and the
game's `round_number()`/`max_round_count()` in its `round`/`max_rounds` fields (every game sends
through it; never build the wrapper by hand); `rank_by(items, client_of,
better)` (`util/ranking.h`) turns a comparator into "1224" placements; `pp::random_int`/
`random_unit`/`random_float`/`random_normal`/`shuffle` (`util/random.h`) are the only randomness —
never `std::rand`, `std::*_distribution` or `std::shuffle`, which differ between libc++ and
libstdc++; and `game->clock_ms()` is the only clock game logic reads (in a scenario it is the
scenario's virtual clock, see Testing). Look a player up by `Client*`
with `find` in `process_input`, never `players[from]` (a late joiner would be inserted) or
`client_repository[id]` (inserts a phantom client). A map or set keyed by `Client*` takes
`ClientIdLess` (`util/client_order.h`) as its comparator: pointer order is heap-address order, which
changes between runs, so the same seed would play a different game.

A game played in rounds derives from `RoundMiniGame<Player>` (`backend/src/minigames/round_minigame.h`;
RightOnTime, Unscrambled and LaunchParty with fixed rounds, ShellShuffle, MemoryMixer and
TeambasedPong with `elimination`), where `Player`
is its player data, `struct X : RoundPlayer { using RoundPlayer::RoundPlayer; ... }` (no default
constructor, so `players[...]` can't insert). The template owns `on_start`/`on_tick`/
`process_input`: it registers the players (`std::map<int, Player> players`, by `client_id`), then
loops round start → PLAYING → ROUND_RESULT. Config in the constructor: `max_rounds`, `elimination`
(also ends at ≤ 1 active player), `round_result_duration`, `end_round_when_all_submitted` and
`end_round_on_timeout` (turn it off when sub-phases use `countdown` too, and call `end_round()`
yourself). Hooks: `on_round_start(round)` (the countdown is stopped; draw this round's randomness,
start the timer), `on_round_tick(dt)` (not on the tick a round starts), `process_round_input` (never
during a round result), `on_round_end(round)` (score, `eliminate()`), `send_round_result()` (also on
a resume) and `ranks_before(a, b)` (the default `getMinigameResult`). Helpers: `find_player(client)`
(never inserts), `submit()`, `eliminate()`, `active_player_count()`, `is_host_or_player()` (the usual
send filter). A removed player is erased. `round_number()` is the round being played, from the tick
its round starts — scenario inputs are timed from it.

### Connection lifecycle

A closed socket **detaches** its `Client` (`ws = nullptr`, `detached = true`) instead of destroying
it, so every `Client*`/`client_id` a minigame holds stays valid and sends to it are silently
skipped. Host/Join acks carry a random `session_token`; the frontend keeps it in memory, and for players
also in sessionStorage (`frontend/src/util/session.ts`) so a player reload resumes, and reconnects through `/resume/:room/:token` with backoff. A
sweep (a 1s `GameLoop` task registered in `websocket.cpp`) removes a player after `PLAYER_RECONNECT_GRACE` (15s) and
destroys the party once the host has been gone `HOST_RECONNECT_GRACE` (30s). A removed player
(`ClientRepository::RemoveClient`) is hidden from every lookup at once — `get_clients()`, sends,
resume, the sweep — but its `Client` stays allocated (`removed = true`) until the party ends
(`ReleaseParty`), so a `Client*` a running minigame still holds never dangles. A game learns a player
left through `clients_changed(id, false)`, not through the pointer. That host grace only
covers a lost connection: a host refresh or closed tab (the page sends close code 4003 on
`pagehide`; a bare browser unload arrives as 1001) ends the party immediately, and the host
session is never persisted, so a host reload always starts fresh. Constants, close codes (4000
party ended, 4001 session expired, 4002 superseded, 4003 host left) and the 5s empty-frame heartbeat
live in `backend/src/util/connection.h`. The host is sent a `Connection` message when a player
drops, returns or is removed; `ConnectionStatus.vue` shows these as Naive UI snackbars and the
client's own reconnecting/terminal states as an overlay. A detached player's name stays reserved
during the grace period.

### FlatBuffers schema system

- Schemas live in `schemes/`, auto-generated by `schemes/builder.sh` (run via `npm run build*`)
- **Phase 1**: recursively scans `schemes/minigamedata/*.fbs`, strips `"Payload"` from table names
  to build `enum GameStateType`, and emits `schemes/payloadtypes/MiniGamePayloadType.fbs`
  (enum + `union GameStatePayload` + the `MiniGamePayloadType` wrapper table, whose `round`/
  `max_rounds` the server fills for round games)
- **Phase 2**: scans `schemes/payloadtypes/*.fbs` (non-recursive), strips `"PayloadType"` from
  filenames to build `enum MessageType`, and emits `schemes/messageClass.fbs`
  (enum + `union Payload` + root `table Message`). It also includes `schemes/shared/*.fbs`: tables
  that are neither a message nor a game state type, e.g. `FBStateTimer` for `Message.timer`
- Because `Message` has a table field (`timer`), flatc's TypeScript has no `Message.createMessage`:
  build a message with `Message.startMessage`/`addType`/`addPayloadType`/`addPayload`/`endMessage`
  (`buildMessage` in `frontend/src/util/flatbufferMessageBuilder.ts`), which also survives future
  `Message` fields. Likewise never call flatc's positional `MiniGamePayloadType.createMiniGamePayloadType`
  (it changes with every wrapper field): build a minigame input with `buildMiniGamePayload(builder,
  minigameName, GameStateType.X, payload)` from the same file, which derives the union tag from the type
- Enum integer values depend on filesystem traversal order — **always reference by name, never by
  number**
- Generated outputs (gitignored, regenerated on every build — **never edit directly**):
  - C++: `backend/src/flatbuffer/messageClass_generated.h`
  - TypeScript: `frontend/src/flatbuffers/*.ts` (barrel: `messageClass.ts`)

---

## Code Standards — Backend (C++)

- **C++23**, CMake + Conan. `file(GLOB_RECURSE ...)` collects sources — nothing to register manually.
  Every `src/` file except `main.cpp` builds into the `PeopleParty-Core` object library, which both
  the server (`PeopleParty-Backend`) and the doctest binary (`Tests`, from `backend/tests/*.cpp`) link
- Dependencies: uWebSockets 20.71.0, FlatBuffers 24.3.25, Box2D 2.4.1 (used only by
  `marble_mania` and `teambased_pong` — not a general dependency every minigame needs), Doctest
  2.4.11 (the `Tests` target; see Testing below)
- **Header guards**: `#ifndef`/`#define`, never `#pragma once`. Most minigame headers use
  `PEOPLEPARTY_BACKEND_{NAME}_H`; several core files (`client.h`, `party.h`, …)
  use shorter legacy guards. Use the `PEOPLEPARTY_BACKEND_` prefix for new files
- **Naming**: classes `PascalCase`; minigame classes are usually `{Name}_MiniGame` but a few
  existing ones are `{Name}_Minigame` (`BusinessBailout_Minigame`, `LaunchParty_Minigame`,
  `RightOnTime_Minigame`) — match whichever file naming a given directory already uses, default to
  `_MiniGame` for new games since it's the majority. Same inconsistency exists in filenames:
  `_mini_game.h/.cpp` (majority) vs `_minigame.h/.cpp` — pick based on precedent, not a fixed rule.
  Methods/variables/members: `snake_case`. Minigame directories: `snake_case`
- **Formatting**: 4-space indent is standard in minigame code (some core files use 2-space).
  Function bodies commonly use Allman braces, but constructors/destructors are frequently written
  K&R-style (`Foo::Foo() : Base() {` on one line) — both appear even within the same file; match
  the file you're editing rather than forcing one style
- **Time constants**: always use the DSL macros in `backend/src/util/defines.h`, never raw
  milliseconds — `SECONDS` (`* 1000`), `MILLISECONDS` (`* 1`), `MINUTES` (`* 60 SECONDS`). Write
  `7 SECONDS`, not `7000`
- **Memory**: raw pointers with manual `new`/`delete` is the default (repositories store by value
  in `std::map` and hand back raw `T*`). The one exception is `marble_mania_map`, which uses
  `std::unique_ptr`/`make_unique` — don't treat that as license to introduce smart pointers
  elsewhere, follow the surrounding file
- **Threading**: there is one thread. Socket callbacks and every game tick run on the uWS event
  loop: `GameLoop` (`util/game_loop.h`) drives everything from one uSockets timer, so there are no
  data races, no locks and no `defer`. Its registry holds one ticker per `Game` whose current state
  ticks; it wakes every 5 ms while any is registered and every 1 s when none is (idle server,
  lobbies, paused games), and registering one switches back at once. There is no timer object for
  game code: a state counts time in `tick(dt)` and its `countdown`. Send through
  `party->send_gamestate()`/`send_message()` (or `MiniGame::send<T>`), which send directly. Never
  start a `std::thread` (`assert_loop_thread()` in sends, input, client create/remove and timer
  registration catches it), and never end a party from a tick (asserted): only socket handlers and
  the sweep do. The asserts run in Debug builds (local, sanitizer, `docker-compose-dev.yml`); the
  published Release image compiles them out
- **Globals**: singletons in `backend/src/util/globals.h`, declared `inline`
  (`party_repository`, `client_repository`)
- **Error handling**: no exceptions anywhere in `backend/src` — early `return` on null/failure.
  No logging framework — `std::cout << ... << std::endl;`
- **FlatBuffer building**: create strings/vectors *before* the table that references them. In a
  minigame, send a payload with `send(filter_lambda, builder, payload)` (`MiniGame::send<T>`), which
  wraps it in `MiniGamePayloadType` with the matching enum pair and the round fields. No game
  builds the wrapper (`CreateMiniGamePayloadType`) by hand
- Reference minigames worth reading: for a round game, `right_on_time` (fixed rounds, a hidden
  countdown) and `launch_party` (sub-phases inside a round on `RoundMiniGame`); for elimination,
  `shell_shuffle` (sub-phases, all-guessed ends the round through the template), `memory_mixer`
  (its own round end after a highlight tick, a custom `getMinigameResult`) and `teambased_pong`
  (Box2D, teams redrawn between rounds, a `clients_changed` override).
  The older `shell_game` was deleted from the repo — don't reference it.

---

## Code Standards — Frontend (Vue 3 + TypeScript)

- **Always `<script setup lang="ts">`**, Composition API only. Section order is `<script>` then
  `<template>`
- **UI libraries**: Tailwind CSS utility classes for layout/spacing/typography, plus
  **Naive UI** (`naive-ui`) for structured components — `NCard`, `NScrollbar`, etc. are used
  throughout results screens, grids, and settings (e.g. `memoryMixer`, `crazyCounting`,
  `unscrambled`, `leaderboard`, `partyManagment`). Don't skip Naive UI in favor of hand-rolled
  markup where an existing component fits
- **`<style>` blocks**: prefer Tailwind, but `<style scoped>` is an accepted and common pattern for
  keyframe/CSS animations that Tailwind can't express — it appears in roughly a dozen components
  (`launchParty`, `rightOnTime`, `highwayHustle`, `marbleMania`, `teambasedPong`, `RotateOverlay`,
  and others), not just one. Reach for it only for animation, not general styling
- **Prettier** (`.prettierrc.json`, exactly enforced): no semicolons, single quotes, 2-space
  indent, 100-char width, no trailing commas. ESLint itself only enforces Vue/TS correctness rules
  (`@vue/eslint-config-prettier/skip-formatting` disables ESLint's own stylistic rules) — Prettier
  is the sole source of truth for formatting
- **TypeScript**: `strict: true` (inherited from `@vue/tsconfig`; `tsconfig.app.json` no longer
  overrides it), enforced by `npm run type-check` in CI. `interface` for object/model shapes, `type`
  for unions. `@/` alias maps to `src/`
- **Reading FlatBuffer payloads**: the generated union accessors (`gamestatepayload()`,
  `payload()`, `partypreppayload()`, `leaderboardpayload()`, `shape()`) return `any`, so never call
  them with a decorative type annotation — use `readPayload(data, SomePayload)` for a minigame's
  `MiniGamePayloadType`, or `readUnion((t) => message.payload(t), SomePayloadType)` for any other
  union (`frontend/src/util/readPayload.ts`). Both infer the type from the constructor and throw if
  the field is absent; neither checks the union discriminator, so dispatch on
  `data.gamestatetype()` first
- **FlatBuffer nulls**: table-vector elements (`payload.results(i)`) and string fields (`.name()`)
  return `T | null`. Guard elements with `const r = payload.results(i); if (!r) continue`, and
  write `r.name() || ''`. `Number()` wrap every FlatBuffer `bigint` field. Names arrive plain (UTF-8,
  exactly as the player typed them): the join URL carries a name percent-encoded, and the backend
  decodes it once and checks it against the name policy (`util/player_name.h`, the form's
  `util/playerName.ts`), so never `decodeURI` a name; show it through `PlayerName.vue`
- **Minigame routing is fully automatic** — `GameManager.vue` loads
  `defineAsyncComponent(() => import(`./${name}/${componentName}View.vue`))` where `name` comes
  from the payload's `minigame()` string. There is **no switch/case to edit** and no manual
  registration; the directory name (camelCase) must exactly match the backend's
  `get_camel_case_name()`, and the files must be named exactly `HostView.vue`/`PlayerView.vue`
  (`npm run check:minigames` at the repo root verifies this, and runs in CI)
- Both views expose `update` against the shared `MinigameView` interface
  (`frontend/src/components/MinigameView.ts`): `defineExpose({ update } satisfies MinigameView)`,
  where `update` is `(data: MiniGamePayloadType) => void` — no return value (`GameManager.vue`
  discards it). Use `satisfies`, not `defineExpose<MinigameView>(...)`: the generic form narrows
  the exposed type to exactly `MinigameView`, hiding the dev-only `__dev*` hooks that four HostViews
  spread into the same object (`...(import.meta.env.DEV ? { ... } : {})`) for the harness routes
- `data-view` on `GameManager.vue`'s container (`<camelName>/<Host|Player>`, set once the real view
  has mounted) is a test contract: the visual suite waits on it. Keep it when touching GameManager
  (`docs/ui-requirements.md` §5 lists every test hook)
- **PixiJS — every canvas minigame uses raw `pixi.js` v8 behind the composables in
  `frontend/src/composables/pixi/`** (`useGameCanvas`, `createEntityLayer`, `useSnapshotBuffer`,
  `loadTexture`, all exported from `@/composables/pixi`). All 7 canvas minigames are migrated and
  `vue3-pixi` has been removed. ESLint (`.eslintrc.cjs`) bans `vue3-pixi` entirely and bans the
  `Application` import from `pixi.js` outside `src/composables/pixi/**` — `Application` is only
  ever constructed by `useGameCanvas`. Importing `Graphics`/`Sprite`/`Container`/`Text` etc. from
  `pixi.js` in a `*GameView.vue` to build display objects is the intended usage
- **The composables**: `useGameCanvas({ container, render, worldSize?, size?,
  backgroundColor?, ... })` owns the `Application` lifecycle (async init/teardown), a shared
  cross-canvas `requestAnimationFrame` loop gated by an explicit `invalidate()` dirty flag (never a
  `maxFPS` cap), and sizing, in one of three modes: `size: () => ({width, height})` trusts a size
  the caller already computed, with no letterboxing math (it wins if `worldSize` is also given);
  `worldSize: {width, height}` letterboxes via the container's own `ResizeObserver` (computing
  `canvas.scale`/`offsetX`/`offsetY`, all `ComputedRef`s — not auto-unwrapped in templates, since
  `canvas` itself isn't a ref) — for fixed-aspect worlds (`highwayHustle`, `teambasedPong`,
  `crazyCounting`, `marbleMania`, `shellShuffle`); neither option fills the container at scale 1
  via the same `ResizeObserver` — for views with no proportional world (`rpsBracket`,
  `businessBailout`). Add your scene graph to `canvas.root`, never `canvas.app.stage`
  directly. `canvas.startAnimating(cb)`/`stopAnimating()` opts into a continuous per-frame `{dt}`
  callback for interpolation (camera easing etc.) on top of the default invalidate-on-push model —
  `startAnimating` is never auto-stopped, call `stopAnimating()` once settled. `createEntityLayer
  (parent, { key, create, update, release? })` is a keyed object pool diffed against a full
  snapshot on every `sync(entities)` call — the replacement for `:key`-driven Application
  recreation when an entity count changes; duplicate keys in one call are dropped (`console.warn`),
  not merged. `useSnapshotBuffer(initial, { invalidate, toHud? })` is a plain non-reactive holder
  for state a render/animate callback reads every frame (`buffer.current`); `push(next)` replaces
  it and always calls `invalidate()`; `toHud` projects the fields a DOM overlay needs into a
  `ShallowRef` safe to read in templates. `initial` must be a real first snapshot, not a
  placeholder — `GameManager.vue`'s 500ms mount debounce means several backend snapshots can arrive
  and be dropped before this is even constructed
- **Sprite textures**: in Pixi v8, `Texture.from(url)`/`Sprite.from(url)` only read the asset
  cache — they never fetch a URL that hasn't been loaded, and silently render `Texture.EMPTY`
  (only a console warning). Always set sprite textures via `loadTexture(sprite, url, invalidate)`,
  which checks `Assets.cache` and falls back to `Assets.load(url)` (deduping in-flight loads)
- **Passing live data into a canvas-owning child component**: default to a prop +
  `watch(() => props.someData, handler, { immediate: true })` in the child (see `marbleMania`), not
  a template-ref `push()` call from the parent — `HostView.vue`'s `update()` typically sets a prop
  and flips `viewState` in the same synchronous tick, so a template ref into the not-yet-mounted
  child isn't populated yet on the very first message (a real bug this fixed). `shellShuffle`'s
  simpler template-ref `push()` call is still fine for a genuinely single-child view with no such
  race — it's not deprecated, just don't reach for it by default in new code. A canvas container
  must exist when `useGameCanvas` mounts, so a view with two canvases behind `v-if` branches needs
  one child component per canvas (see `teambasedPong`'s `TeambasedPongPrepView`/`GameView`)
- Reference components — `shellShuffle` (simple: one shared `Graphics`, redrawn on
  `invalidate()`) and `marbleMania` (complex: pooled `createEntityLayer` entities across z-ordered
  containers, `startAnimating` camera easing, prop+`watch` data intake, plus a third "static
  one-shot canvas" tier in `MarbleManiaResultsView.vue`) are the primary references — read these
  first for any new canvas minigame. The other five (`highwayHustle` — sprites via `loadTexture`,
  results slots as a precomputed constant; `teambasedPong` — two canvases, `dt`-based smoothing;
  `crazyCounting`, `rpsBracket`, `businessBailout` — the last two self-measuring) follow the same
  thin `HostView.vue` + `{Game}Processor.ts` + canvas-owning `{Game}GameView.vue` split. See
  Development Workflows below for their live dev harness routes. `memoryMixer` remains the
  reference for non-canvas, Naive UI grid layouts. `shellGame` was deleted — don't reference it,
  even if you see stray build artifacts mentioning it in `frontend/dist/`
- **Stores**: Pinia, all setup-style (`defineStore('id', () => { ... })`), read with
  `storeToRefs`. Ids: `websocket` (`confettiStore.ts`), `view` (`viewStore.ts`), `color`
  (`colorStore.ts`), `releases` (`releasesStore.ts`). The WebSocket sets
  `binaryType = 'arraybuffer'`; every message is a FlatBuffer `Message`
- **Styling globals**: the theme colours are `PALETTE` in `src/stores/colorStore.ts`, which
  `main.ts` writes to the `--color-*` CSS variables (`applyPalette`) before the app mounts; never
  read them back from CSS at startup (WebKit can run the app before the stylesheet applies).
  `tailwind.config.js` maps those variables to the `primary`/`secondary`/`text` color tokens (plus
  `-light`/`-dark` variants). `src/assets/main.css` holds the `@tailwind` directives and the same
  colours in `:root` for the first paint; `font-kanit` is set on the app root. `body` and `#app`
  take `100dvh`, with `calc(var(--vh, 1vh) * 100)` (set by `main.ts` for every client) as the
  fallback; never `vh`/`h-screen` (spec §4, H9). **Host scale:** `HostRoute.vue` puts `host-scale` on
  `<html>`, whose font-size is `min(100vw / 120, 100dvh / 67.5)`: rem is 16 px at 1920×1080, 32 px
  at 4K and about 9.4 px at 1366×635. So a host view is designed once at 1080p in rem (Tailwind's
  sizes are rem) and fits every host; never size host DOM in px or `vw`. Player pages keep 16 px.
  Naive UI's sizes are rem too (`REM_SIZES` and the Card paddings in `App.vue`'s theme overrides),
  so its components follow the host scale. Naive sets a card content's font-size itself: put a
  card's text size on a child, or as `!text-*` in its `content-class`
- **Shared layout pieces** (`components/shared/`, spec `docs/ui-requirements.md` §2–§5):
  `PlayerFrame` (every player page: the 480 px column, safe-area padding, `RotateOverlay`; used by
  `JoinRoute.vue`, so a view never adds its own), `PlayerName` (every name in the DOM: `truncate
  min-w-0`, `dir="auto"`, a `title`), `AutoScrollList` (every host list of players: bounded with
  `flex-1 min-h-0`, it auto-scrolls when it doesn't fit and shows "+X more" past its speed cap),
  `MoreCount` (a "+M more" carrying `data-overflow-count`); `composables/useRenderedNames.ts` (the
  `data-rendered-names` hook of a canvas that draws names) and `fitText` in `@/composables/pixi`
  (truncate a Pixi `Text` with an ellipsis)
- Routes: `host`, `join`, `info`, `releases`, defined in `frontend/src/router/index.ts` with
  lazy-loaded route components (`createWebHistory`). `/` redirects mobile devices to `/join` and
  everything else to `/host` via `isMobile()` (`src/util/detectmobilebrowser.ts`); six dev-only
  `/dev/*` routes (see Development Workflows) and a catch-all redirect to `/` complete the list
- Frontend dependencies: Vue 3, Vue Router, Pinia, pixi.js v8, Tailwind CSS 3, Naive UI,
  `flatbuffers` (runtime for the generated code), `vue-flip` (memoryMixer), `date-fns`

---

## Code Standards — FlatBuffer Schemas

- Directory per game: `schemes/minigamedata/{GameName}/` (PascalCase). Tables: PascalCase +
  purpose suffix (`{GameName}HostPayload`, `...PlayerInputPayload`, `...ResultPayload`, etc.).
  Helper/sub-tables: `FB`-prefixed (`FBVec2`, `FBTeamPlayer`). Fields: `snake_case`
- Enums: `PascalCase` name, default underlying type `: byte`, with **`SCREAMING_SNAKE_CASE`**
  values for game constants (`TEAM_A`, `ROCK`) vs `PascalCase` for protocol-level enum values
  (`Host`, `Join`). One existing exception worth knowing about: `MarbleMania`'s `FBEntityType` uses
  `: ubyte` with PascalCase values (`Marble`, `Obstacle`) — don't copy that for new schemas, use
  the standard `: byte` + SCREAMING_SNAKE_CASE convention instead. Also avoid the raw
  `phase: byte`/`game_phase: ubyte` pattern seen in a couple of payloads that mirrors an enum
  without actually using it — declare and reuse the real enum type
- **No `namespace` declarations, no `file_identifier`** — genuinely zero exceptions across every
  `.fbs` file in the repo, the generated ones included. Every schema file ends with `root_type {MainTableName};`
- Joystick-based games reuse the shared `JoystickDataPayload.fbs`/`JoystickEventPayload.fbs` at the
  root of `schemes/minigamedata/` — don't create new ones

---

## Development Workflows

**Full stack (Docker):**
```bash
npm run start  # installs deps, builds schemas, starts docker-compose-dev
```

**Backend only:**
```bash
cd backend
conan install . --output-folder=build --build=missing --settings=build_type=Debug
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/PeopleParty-Backend
./build/Tests                 # doctest suite (or: ctest --test-dir build)
```

**Watching a scenario live** (dev only; see Testing for what a scenario is): start the backend with
`PP_SCENARIO=<name>` (e.g. `PP_SCENARIO=launch_party_basic ./build/PeopleParty-Backend` from
`backend/`; an unknown name prints the list) and open the host page (`npm run dev` in `frontend/`).
Every hosted party gets the scenario's bots in the lobby and only its game, for 1 round (a
`<key>_crowd` scenario fills the lobby with the 16-name crowd roster). Press Start
to watch the real host views play the script in real time; Start again after the leaderboard replays
the identical game (the backend logs each play's placements and a frame digest). Phones can't join a
scenario party, and the replay is only identical while it is the only party on that backend (the
random source is shared).

**Sanitizer builds and the chaos client** (race/crash checks, see
`docs/archive/backend-infrastructure-plan.md`). `PP_SANITIZER` (`thread`, `address`, `undefined`,
comma-combinable except thread+address) adds `-fsanitize=…`; use one build folder per sanitizer,
reusing `build/`'s Conan toolchain:
```bash
cd backend
cmake -S . -B build-tsan -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug -DPP_SANITIZER=thread
cmake -S . -B build-asan -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug -DPP_SANITIZER=address,undefined
cmake --build build-tsan && cmake --build build-asan
cd ..
npm run chaos -- --game launch_party --players 4 --loops 2   # against a backend already running on :7899
scripts/chaos-client/sanitizer-run.sh backend/build-tsan backend/build-tsan/chaos-logs   # every registered game, summary
# TSan and ASan sweeps side by side, 6 games at once each (about 2 minutes instead of 20)
PORT_BASE=17900 CHAOS_JOBS=6 scripts/chaos-client/sanitizer-run.sh backend/build-tsan backend/build-tsan/chaos-logs &
PORT_BASE=18000 CHAOS_JOBS=6 scripts/chaos-client/sanitizer-run.sh backend/build-asan backend/build-asan/chaos-logs &
wait
```
With no game arguments after the two folders, the runner plays every key in the minigame registry.
It gives every game a fresh backend on its own port (`PORT_BASE + i`, through the
`PP_PORT` environment variable the backend reads; it defaults to 7899, which nginx and the compose
files expect, so deploys never set it) and runs `CHAOS_JOBS` games at once (default 4).
`scripts/chaos-client/` is a small Node ≥ 22 TypeScript client (`tsx`): a host plus bots playing
one minigame with random valid input, random pauses, a bot drop/resume, and a host leave (close 4003)
mid-minigame on the last loop (`--host-leave every` for a fresh party each loop). It fails when the
server dies or a game never reaches the leaderboard; it checks no outcomes. It imports the
generated `frontend/src/flatbuffers/*`, so the schemas, the backend binary and the client must come
from the same `npm run build:macos` run (`GameStateType` values depend on filesystem order).

**Frontend only:**
```bash
cd frontend
npm install
npm run dev  # binds 0.0.0.0 for mobile device testing on the same network
```

**PixiJS dev harnesses** (dev only, once the frontend dev server above is running):
```
http://localhost:5173/dev/pixi-playground            # synthetic composable regression/reference check
http://localhost:5173/dev/shellshuffle-harness       # mounts the real ShellShuffleGameView + __devPush hook
http://localhost:5173/dev/marblemania-harness        # mounts the real marbleMania HostView + __devUpdateHost hook
http://localhost:5173/dev/highwayhustle-harness      # real highwayHustle HostView + __devUpdateHost/__devUpdateResult
http://localhost:5173/dev/teambasedpong-harness      # real teambasedPong HostView + __devUpdateRoundPrep/__devUpdateHost
http://localhost:5173/dev/businessbailout-harness    # real businessBailout HostView + __devUpdateHost/__devUpdateResults
```
All six are `import.meta.env.DEV`-gated routes in `frontend/src/router/index.ts`, never present
in a production build. `/dev/pixi-playground` exercises `useGameCanvas`/`createEntityLayer`/
`useSnapshotBuffer` (`frontend/src/composables/pixi/`) against synthetic scenarios — see
`frontend/README.md` for what it shows and how to read it. `/dev/shellshuffle-harness` drives the
canvas-owning child directly (no mount-race to worry about there); the others mount the real
`HostView.vue` and drive it through the same prop-setting path `update()` uses, which is what
makes them able to catch mount-timing/data-race bugs a shortcut into the child would hide. They
feed already-parsed plain objects, so the `*Processor.ts` FlatBuffer decode layer is **not**
exercised — changes there need a real backend. Use these to manually re-verify a canvas minigame
after touching it.

**Schema regeneration** (required after any `.fbs` change — errors from stale generated code are
cryptic):
```bash
npm run build:macos   # or build:nix / build:windows
```

### Docker architecture

Three services: `nginx` (reverse proxy, routes `/confetti/` → backend, internal port 80),
`client` (Vue SPA, internal port 80), `api` (C++ backend, internal port 7899). Only nginx is
exposed to the host — `7789:80` in dev/prod (`docker-compose-dev.yml`, `docker-compose.yml`),
`7889:80` in staging. Production/staging pull pre-built images from `ghcr.io/kraanter/peopleparty*`
and don't publish `api`/`client` ports directly; they're only reachable through nginx's internal
proxy.

### Testing

- CI (on PRs to `main`/`staging`): `.github/workflows/frontend-checks.yml` runs the frontend
  `type-check`, `lint:check` and `format:check`, plus `npm run check:minigames` (backend ↔
  frontend minigame name coupling, `scripts/check-minigame-names.mjs`);
  `.github/workflows/backend-tests.yml` builds and runs the backend `Tests` (Debug, Ubuntu) — run
  the same commands locally before pushing
- Frontend: the visual suite (`frontend/tests/visual/`, Playwright, not in CI yet). `npm run
  test:visual` in `frontend/` records the scenario fixtures (below) from `backend/build`, replays
  each one through the production build with no backend (a mocked socket on a fake page clock),
  and screenshots every screen at every device size of `docs/ui-requirements.md` §1 into
  `frontend/test-results/visual/` (contact sheets, `gallery.html`, `report.md`). At every screenshot
  it runs the §5 checks (`tests/visual/audit.ts`, proven on broken markup in `audit.spec.ts`: run
  `--game audit`) and judges the failures against the known-issues ledger
  `tests/visual/known-issues.json`: the run is red on a NEW failure, a FIXED one (a listed failure
  that now passes: remove it with `--prune-ledger`) or a STALE entry. `--record-ledger` adds the NEW
  failures as "untriaged" (real failures a check fix uncovers, each given a note at once; never for
  a new game's own screens: a newly finished game gets entries only for shared causes, owner
  2026-12-18). Since the frontend fixes (2026-12-21) the ledger holds only the owner's three
  by-design rulings, and no shared cause. **Claude runs it, reads the report and contact sheets, reviews and
  triages with the `verify-ui` skill.** A full run takes about 18 min on 10 cores; one DOM game
  about 2 min. Narrow it with
  `--game <key>`, `--fixture basic|crowd`, `--role host|player`, or reuse fixtures with
  `--fixtures <dir>`; `--headed --realtime --game <key> --role player:<name>` plays one replay at
  real speed to watch. It needs `npx playwright install chromium webkit` once, port 4173 free, and
  the network on its first run (Google Fonts are cached in `node_modules/.cache/pp-visual/`)
- Backend: a doctest `Tests` binary (`backend/tests/*.cpp`, run `./build/Tests` or
  `ctest --test-dir build` from `backend/`; about 10 s), run in CI. Sends are direct and `Client::send` is a no-op without
  a socket, so tests can build parties with socket-less clients; drive timers by calling
  `GameLoop::run_due(now)` with a chosen time (`tests/game-loop-test.cpp`). `tests/test-party.h`
  wraps that: a host-plus-bots party with one minigame enabled, stepped on virtual time
  (`GameLoop::set_test_now`, so input sent between steps happens at that time too) — see
  `tests/game-flow-test.cpp`. `tests/minigame-registry-test.cpp` covers the registry, the settings
  it builds and the queue. `tests/minigame-idle-test.cpp` plays every minigame start to finish
  with idle players (a new minigame must end on its own, and place every player:
  `Game::last_result()`), one row per finished game in `tests/minigame-test-cases.h` (its expected
  screens, and `players_stress`: the idle and removed-player runs again with 32 players, or 0 where
  the registry's maximum is lower; a coverage case fails for an entry without `local_only` that has
  no row — a game still being built gets none), and
  `tests/minigame-stage-test.cpp` pins the MiniGame stage machine, `tests/round-minigame-test.cpp`
  the `RoundMiniGame` round loop. `tests/player-removed-test.cpp`
  removes a player mid-game in every minigame (the same rows) — run it on the ASan build after touching a game's
  player bookkeeping. `GameState::live_count()` checks finished states are freed
  (LeakSanitizer doesn't run on Apple silicon). CMake globs `tests/*.cpp` and `src/**` at configure
  time: re-run `cmake -S . -B build` after adding a test or source file. The
  Docker image builds only `--target PeopleParty-Backend`, as Release unless the `BUILD_TYPE`
  build arg says otherwise (`docker-compose-dev.yml` passes `Debug`). For races and crashes use the sanitizer
  builds plus the chaos client (Development Workflows above)
- **Scenarios** (`backend/src/dev/`, Phase 2c): scripted bot players inside the backend play one
  minigame from a fixed seed, with timed inputs and expected placements — per finished minigame a
  `<key>_basic` (4 players) and a `<key>_crowd` (`crowd_players(16)`, the name roster of
  `docs/ui-requirements.md` §2; 12 for HighwayHustle), in its file in `src/dev/scenarios/` (listed
  in `scenarios.cpp`), the regression baseline for any change to a game's logic. `Scenario::players`
  are the plain names a person types, and the director creates each bot with its plain name, as a
  real join stores it. A `ScenarioInput` is `{player, round, at, build}`: `at` ms after the PLAYING start
  (`round = 0`) or after round N starts (`MiniGame::round_number()`), so an early round end doesn't
  shift later inputs. `build` returns the payload and may read the running game through a public
  accessor for the answer (`correct_guess()`, `is_target_cell()`, …). The `ScenarioDirector` (owned
  by `Game`) adds the bots (`Client::scripted`), pins the settings, calls `pp::seed` right before the
  minigame is constructed, and sends each input through `Game::deliver_input` before the tick it is
  due in, with `clock_ms()` on a virtual clock. `tests/scenario-test.cpp` plays every scenario
  twice: expected placements, no input that fell due outside PLAYING or was never sent, and the
  same placements and frame digest on the replay. `physics` scenarios (Box2D/float games) check
  exact placements only on macOS arm64, where they were recorded. An `any_seed` scenario (its order
  holds whatever the seed: inputs read the answers from the game) is also played with 5 other seeds.
  To write one: add the file and
  its table entry, run `PP_SCENARIO_PRINT=1 ./build/Tests -tc=Scenarios -sc=<name>` for the actual
  placements, an input trace and its playability stats (bytes per recipient, the slowest tick),
  check they are what the script intends, and paste them in. Watch
  it live with `PP_SCENARIO` (Development Workflows above). A finished minigame gets both scenarios
  (`scenario-test` fails for an entry without `local_only` that lacks one). Every first run records
  each client's frames (`src/dev/frame_recorder.h`, hooked into `Party::send_message`):
  `PP_SCENARIO_RECORD=<dir> ./build/Tests -tc=Scenarios` writes `<dir>/<scenario>.json`, the
  fixtures the frontend visual suite replays (`docs/archive/test-infrastructure-plan.md`), with each bot's
  input times (for the visual suite's `/before-input` checkpoints) — regenerated from the current
  build, never committed

---

## Key File Locations

**Backend**: entry `backend/src/main.cpp` · WS handler `backend/src/websocket.h/cpp` · party
`backend/src/party.h/cpp`, `party_repository.h/cpp` · client `backend/src/client.h/cpp`,
`client_repository.h/cpp` · orchestrator `backend/src/game.h/cpp` · state base
`backend/src/game_state.h/cpp` · minigame base `backend/src/minigames/minigame.h/cpp` · round template
`backend/src/minigames/round_minigame.h` · game loop
`backend/src/util/game_loop.h/cpp` · countdown `backend/src/util/countdown.h` · randomness
`backend/src/util/random.h` · placements `backend/src/util/ranking.h` · time macros `backend/src/util/defines.h` · globals
`backend/src/util/globals.h` · outbound message builders
`backend/src/util/flatbuffer/flatbuffer_message_builder.h/cpp` · shared typedefs
`backend/src/util/typedefs.h` · `Client*` map order `backend/src/util/client_order.h` ·
scenarios `backend/src/dev/` (director `scenario_director.h/cpp`, types and crowd roster
`scenario.h`, frame recorder `frame_recorder.h/cpp`, one file per
game in `scenarios/`) · per-socket data `backend/src/util/socketdata.h` · reconnect
grace/close codes/heartbeat `backend/src/util/connection.h` · minigame registry (keys, player
bounds, `local_only`, constructors) `backend/src/minigames/minigame_registry.h/cpp` · minigame
settings/enable flags `backend/src/partyprep/party_settings.cpp` · generated header
`backend/src/flatbuffer/messageClass_generated.h`

**Frontend**: root `frontend/src/App.vue` · bootstrap `frontend/src/main.ts` · WS store
`frontend/src/stores/confettiStore.ts` · view state `frontend/src/stores/viewStore.ts` · router
`frontend/src/router/index.ts` · minigame loader `frontend/src/components/GameManager.vue` ·
FlatBuffer barrel `frontend/src/flatbuffers/messageClass.ts` · message and minigame-input builders
(`buildMessage`, `buildMiniGamePayload`) `frontend/src/util/flatbufferMessageBuilder.ts` · joystick builder
`frontend/src/util/joystickMessageBuilder.ts` · payload readers `frontend/src/util/readPayload.ts` ·
minigame view contract `frontend/src/components/MinigameView.ts` · theme colors
`frontend/src/stores/colorStore.ts` · global CSS `frontend/src/assets/main.css` · mobile detection
`frontend/src/util/detectmobilebrowser.ts` · resumable session `frontend/src/util/session.ts` ·
connection overlay/snackbars `frontend/src/components/ConnectionStatus.vue` · minigame settings and
player-count warnings `frontend/src/components/partyManagment/PartySettings.vue`

**Schemas**: builder `schemes/builder.sh` · protocol payloads `schemes/payloadtypes/` · minigame
payloads `schemes/minigamedata/` · generated `schemes/messageClass.fbs`,
`schemes/payloadtypes/MiniGamePayloadType.fbs`

**Infra**: nginx `nginx/default.conf` · dev compose `docker-compose-dev.yml` · prod compose
`docker-compose.yml` · CI `.github/workflows/frontend-checks.yml`, `backend-tests.yml` · name-coupling check
`scripts/check-minigame-names.mjs` · chaos client and sanitizer runner `scripts/chaos-client/`

**Open bugs**: `docs/known-bugs.md` · **Changelog** (per release, for the owner's release notes):
`docs/changelogs.md` · **UI suggestions** (soft warnings, review findings and
real-device checks for the owner): `docs/ui-suggestions.md` · **Backlog** (open items no plan
schedules: deferred upgrades, product questions, follow-ups): `docs/backlog.md` · **Archived plans**
(done, kept for reference, the frontend fix plan's F phases included): `docs/archive/`

**Skills** (`.claude/skills/`): `create-minigame-schemas`, `create-minigame-backend` (build, then
finish), `create-minigame-frontend`, `verify-ui` (run, review and triage the visual suite)

---

## Common Gotchas

- Always rebuild schemas after `.fbs` changes — stale generated code produces cryptic errors
- A new minigame needs one entry (one line, alphabetical) in
  `backend/src/minigames/minigame_registry.cpp` — creating the class isn't enough to make it
  appear in the settings or the queue. That file is the only one that includes minigame headers.
  The entry's `key` is the **snake_case backend folder name** (`"shell_shuffle"`), not the
  camelCase name: it's the settings key the host toggles. `npm run check:minigames` checks every
  folder has exactly one entry and that its `make<Class>` is a class from that folder. `Tests`
  then requires a `<key>_basic` and a `<key>_crowd` scenario and a `tests/minigame-test-cases.h`
  row for every entry without `local_only`
- Player limits live only in the registry entry (`.min_players`, `.max_players`, defaults 1 and -1
  = no limit), never in the constructor. The host's settings receive them in `FBMiniGameSetting`
  (`min_players`/`max_players`), so the frontend needs no copy
- `.local_only = true` in a registry entry hides that game from the settings everywhere except
  localhost (a host whose `Host` header contains "localhost"). The old `disabled` marker file is
  gone, and the check script rejects one
- `get_camel_case_name()` (backend) must exactly match the frontend component directory name and
  `camelCase(folder name)` — mismatches silently fail to route. Build payloads with
  `builder.CreateString(get_camel_case_name())`, never a hardcoded copy of the string.
  `npm run check:minigames` (and CI) catches all of these
- Everything runs on the uWS loop thread, game ticks included — never start a thread, and never
  end a party from inside a tick (both asserted in Debug builds)
- FlatBuffer strings/vectors must be created before the table that references them
- `Number()` every FlatBuffer bigint, `x.name() || ''` every FlatBuffer string (names arrive plain:
  never `decodeURI` one), and read unions via `readPayload`/`readUnion`, on the frontend
- Never hardcode `GameStateType`/`MessageType` integer values — they depend on filesystem
  traversal order in `builder.sh`
- `GameManager.vue` needs no edits when adding a minigame — routing is automatic dynamic import,
  not a switch statement
