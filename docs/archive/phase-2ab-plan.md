# Phase 2a + 2b: tick/countdown core and MiniGame lifecycle base

> **Completed** (archived 2026-12-21), with phases 2a and 2b of `docs/archive/backend-infrastructure-plan.md`. Kept for reference.

## Context

`docs/archive/backend-infrastructure-plan.md` is the source of truth (Recommendations B and C,
"Prerequisites for determinism"). Phase 1 put all game logic on the uWS loop thread. Phase 2a adds a
fixed-step tick and a `Countdown` per state, stamps a time-left into every message, and makes state
transitions happen at safe points (finished states are deleted instead of leaked). Phase 2b builds the
`MiniGame` lifecycle base on top of that, migrates all 11 minigames mechanically and deletes
`ThreadTimer`.

**Decisions made in this planning session (owner, 2026-12-11):**
- 2a and 2b are planned together. 2a's legacy glue (minigames at `tick_interval = 0` still on
  `ThreadTimer`) only exists to be deleted in 2b. Implementation can still be split across two
  sessions. **Verification is split:** fast checks at the 2a checkpoint, the full sanitizer sweep
  once at the end of 2b. 2c is planned separately once 2b's API exists.
- **Step 0:** make the sanitizer sweep parallel (`PP_PORT` + a jobs option in `sanitizer-run.sh`),
  so the ~20 min sequential run takes a few minutes. Deploys are unaffected: `PP_PORT` defaults to
  7899, which `nginx/default.conf:54` and `docker-compose-dev.yml:27` expect, and nothing sets it
  outside the runner.
- **Remove `party->settings->number_of_rounds++`** (`game.cpp:220`). A skipped minigame already
  doesn't advance `current_round`, so the increment plays one extra game per skip and makes the
  host's round setting creep up.

---

## Step 0: a parallel sanitizer sweep (before any 2a code)

**`backend/src/websocket.cpp`:** a `listen_port()` helper.
- It reads `PP_PORT` with `std::getenv` and `std::strtol`. An unset or invalid value (outside
  1–65535) means 7899, and an invalid one also gets a log line.
- `.listen(port, …)` and the "Listening on port" line both use it.
- Add a log line when `listen_socket` is null ("failed to listen on port N"). Today a busy port
  fails silently.

**`scripts/chaos-client/sanitizer-run.sh`:**
- New environment variables, documented in the header comment:
  - `CHAOS_JOBS`: games run at once, default 4;
  - `PORT_BASE`: default 7899. Game *i* gets `PORT_BASE + i`.
- Move the per-game body into a `run_game <game> <port>` function:
  - it starts the backend with `PP_PORT=$port`;
  - it waits for that port;
  - it runs `npm run --silent chaos -- --url ws://localhost:$port --game … ${CLIENT_ARGS}`;
  - it writes its row, FAIL lines and `report_sites` to `$LOGS/$game.row`.
- After every job finishes, `summary.txt` is assembled in game order, so the output stays exactly
  as it reads today.
- Limit the jobs by polling the running pids with `kill -0` and `sleep 1`. Don't use `wait -n`:
  `/usr/bin/env bash` on macOS can be bash 3.2.
- Check every port is free up front, instead of only 7899.
- Remove the "Port 7899 must be free … runs are sequential" comment.
- The exit code is still non-zero if any game failed.
- TSan and ASan run at the same time with different bases. Document this in `CLAUDE.md`
  ("Sanitizer builds"):
  ```bash
  PORT_BASE=17900 CHAOS_JOBS=6 scripts/chaos-client/sanitizer-run.sh backend/build-tsan backend/build-tsan/chaos-logs-2b &
  PORT_BASE=18000 CHAOS_JOBS=6 scripts/chaos-client/sanitizer-run.sh backend/build-asan backend/build-asan/chaos-logs-2b &
  wait
  ```

**Verify Step 0:** run the parallel sweep on today's code (Phase 1 state). It has to reproduce
"Appendix: Phase 1 results":
- TSan: 0 reports;
- ASan: only crazy_counting's out-of-bounds read;
- 11/11 games pass.

Record the wall-clock time against the ~20 min sequential run.

---

## Phase 2a: tick and countdown core

### New: `backend/src/util/countdown.h` (header-only)
The API from Recommendation B, with these semantics:
- `start(d)`: running and visible;
- `start_hidden(d)`: running, but reports -1;
- `stop()`: not running. `remaining()` is 0, it never expires, and it reports -1;
- `tick(dt)`: `remaining = max(0, remaining - dt)` while running;
- `expired()`: running and `remaining == 0`. It stays true until the next start or stop;
- `public_time_left()` / `public_duration()`: -1 unless running and visible.

### Protocol: `Message.timer`
- New `schemes/shared/StateTimer.fbs`: `table FBStateTimer { time_left: int = -1; duration: int = -1; }`
  plus `root_type FBStateTimer;`.
- `schemes/builder.sh`, phase 2:
  - before the payloadtypes loop, emit `include "shared/<name>.fbs";` for each
    `schemes/shared/*.fbs`;
  - add `timer: FBStateTimer;` as the **last** field of `table Message`.

  flatc resolves includes relative to `schemes/`, exactly like the existing `payloadtypes/` ones.
- Regenerate with `npm run build:macos`. The chaos client imports the same generated TS.
- **Deviation, found during implementation:** with a table field in `Message`, flatc's TS no
  longer generates `Message.createMessage`. A scalar field doesn't help either: the generated
  `createMessage` then *requires* the new arguments. So the two callers switch to
  `startMessage`/`addType`/`addPayloadType`/`addPayload`/`endMessage`, which future `Message`
  fields can't break:
  - `frontend/src/util/flatbufferMessageBuilder.ts`;
  - `scripts/chaos-client/protocol.mts`.

  This is the one frontend edit in 2a. `type-check` covers it.

### `GameState` (`game_state.h/.cpp`)
- Constructor `GameState(Game* game, int tick_interval)`. It stores `const int tick_interval`, plus
  a public `Countdown countdown`. Add `inline constexpr int DEFAULT_TICK_INTERVAL = 100 MILLISECONDS`.
- New virtuals:
  - `start()`: default no-op, called when the state becomes current;
  - `tick(int dt)`: default no-op.
- **Moved out of `GameState` into `MiniGame`, for 2a only:** `update(int)` (pure) and
  `int update_interval`. Seven minigames write `update_interval`.
- `set_paused(bool)` gets **one base implementation**. Today `MiniGame::set_paused` and
  `Leaderboard::set_paused` are identical:
  - if the value changed: set `paused`, call the protected hook `on_pause_changed(bool)` (default
    no-op), then `game->refresh_ticker()`;
  - always broadcast `buildPauseMessage`.
- `finished()` becomes a **non-virtual** protected `{ game->state_finished(this); }`.
- **`static int live_count()`:** constructed minus deleted states. Added during implementation
  (2a): LeakSanitizer doesn't run on Apple silicon, so it's the only way a test can prove that
  finished states are freed.

### `Game` (`game.h/.cpp`)
- **Delete** the `nextGameState<T>` template.
- **Add:**
  - `start()`;
  - `advance(int elapsed)`;
  - `state_finished(GameState*)`;
  - `GameState* current_state() const`;
  - `refresh_ticker()`.

  New members: `pending_state`, `accumulator`, `LoopTimerId ticker`, `last_advance`. Add
  `MAX_CATCHUP_STEPS = 3`.
- **The constructor** only sets `pending_state = new PartyPrep(this)`. `Party::start_game()`
  becomes `game = new Game(this); game->start();`, and `Game::start()` applies the pending state.
  That way `party->game` is already set when PartyPrep's first send stamps a timer.
- **`state_finished(s)`:** ignored if `s != current_gamestate` or `pending_state` is already set.
  Otherwise:
  - **MiniGame** (`dynamic_cast`): set `game_finished` with today's round check, which moves here
    from `MiniGame::finished`. Then `update_leaderboard(mg->getMinigameResult())` (called once:
    RPS pops a stack), then `pending_state = new Leaderboard(this)`;
  - **PartyPrep or Leaderboard:** `pending_state = next_state()`. That is today's
    `handle_new_minigame`, which now *returns* the new state (a MiniGame, a Leaderboard when every
    game was skipped, or a new PartyPrep on reset) instead of assigning it. It no longer calls
    `start()`/`update(0)`.
  - **Delete `number_of_rounds++`** (owner decision).
  - Then `refresh_ticker()`.
- **`apply_pending_transition()`:** `while (pending_state)`:
  - `old = current`, `current = pending`, `pending = nullptr`;
  - `delete old`;
  - `accumulator = 0`;
  - `current->start()`;
  - `refresh_ticker()`.

  The loop covers a `start()` that finishes at once.
- **Safe points**, where `apply_pending_transition()` runs:
  - the end of `process_input`, `clients_changed` (after the leaderboard-map bookkeeping),
    `client_resumed` and `host_disconnected`;
  - the start of `advance` and after each step inside it.
- **`advance(elapsed)`:** the accumulator loop from Recommendation B. Then, if
  `accumulator >= tick_interval` after `MAX_CATCHUP_STEPS`, set it to 0. Drop the backlog, the same
  rule as Phase 1's timers.
- **`refresh_ticker()`:**
  - `want = pending_state || (current && current->tick_interval > 0 && !current->paused)`.
  - Turning on: `last_advance = GameLoop::wake_time()`, `accumulator = 0`,
    `ticker = GameLoop::add([this] { on_wake(); }, LOOP_RESOLUTION, LOOP_RESOLUTION)`.
  - Turning off: `GameLoop::remove(ticker)`.
  - `on_wake()`: `elapsed = wake_time() - last_advance`, then `advance(elapsed)`, then
    `refresh_ticker()`.
  - **Why reuse the existing registry:** the idle cadence (`resolution()` is fast while anything is
    registered), the catch-up cap and the `in_timer_callback()` "never end a party from a tick"
    assert all apply unchanged. A legacy `finished()` fired from a ThreadTimer registers the ticker
    and is applied one wake (5 ms) later.
- **Pause messages move to `Game::process_input`:** `MessageType_Pause` →
  `current->set_paused(...)`. Delete the copies in `MiniGame::process_input` and
  `Leaderboard::process_input`.
- **`~Game`:** `GameLoop::remove(ticker)`, then delete current, pending and the queue.

### `GameLoop` (`util/game_loop.h/.cpp`)
- Add `static Clock::time_point wake_time()`: the `now` of the current `run_due`, otherwise
  `Clock::now()`. This lets tests drive game time through `run_due(t)`.
- `GameLoop::add` computes `next_due` from `wake_time()` instead of `Clock::now()`.
  - **Why:** a ThreadTimer armed *inside* a callback during a virtual-time `run_due(t)` would
    otherwise be due relative to real time, look overdue, and fire in catch-up bursts.
  - In live play the difference is the few µs since the wake began. Timers armed in a wake now line
    up with that wake, which drifts less.
  - The existing game-loop tests arm timers outside `run_due`, so they're unaffected.
- Update the comments: registrations are now ThreadTimers and ticking games.
- Added during implementation: `set_test_now(t)`/`clear_test_now()`, tests only. Input a test sends
  between `run_due` steps otherwise reads the real clock, so a re-armed ticker would compute a
  huge elapsed time. `remaining()` also counts from `wake_time()`.

### `Party` (`party.h/.cpp`)
- Merge the three identical `send_gamestate`/`send_party_prep`/`send_leaderboard` bodies into one
  free function:
  `std::string finish_message(FlatBufferBuilder&, MessageType, Payload, Offset<>, const Countdown*)`.
  - It creates the `FBStateTimer` **before** `CreateMessage`, and only when
    `public_time_left() >= 0`.
  - It's declared in `party.h` so tests can call it.
- The `Countdown*` is `game ? &game->current_state()->countdown : nullptr`.
- `FlatbufferMessageBuilder` messages stay timer-less.

### States migrated in 2a
- **Leaderboard:**
  - `GameState(game, 1 SECONDS)`;
  - `start()`: `countdown.start(game_finished ? 120 SECONDS : 10 SECONDS)`, then send;
  - `tick()`: send, then `if (countdown.expired()) finished()`;
  - `leaderboard_time_left = countdown.remaining()`.
  - Delete the `ThreadTimer`, `remaining_time`, `pause`/`resume`, the `set_paused` override and the
    `timer.clear()` before the skip `finished()`s.
  - Behaviour stays the same: it sends 10000, 9000, … 0, and ends at 0.
- **PartyPrep:**
  - `GameState(game, 0)`;
  - `update()` becomes a private `send_lobby_state()`;
  - `start()` sends the settings and then the lobby state. That's a superset of today, where the
    first lobby sent only settings and the return-to-lobby sent only the lobby state;
  - `set_paused` is overridden as a no-op, because the lobby isn't pausable (today's behaviour).
- **MiniGame (legacy until 2b):**
  - `GameState(game, 0)`;
  - `start()` overrides `GameState::start` and still calls `start_introduction()`;
  - `on_pause_changed` calls `pause()`/`resume()`;
  - delete `MiniGame::finished` and `MiniGame::set_paused`.
  - The 11 minigames don't change in 2a.

### Tests (2a), in `backend/tests/`
- **`countdown-test.cpp`:** start, tick, expiry, hidden → -1, stop → never expires.
- **`message-timer-test.cpp`:** `finish_message` with a visible, a hidden and a null countdown.
  Read back `message->timer()`.
- **`game-flow-test.cpp`:** run `Tests` from `backend/`, because `PartySettings` scans
  `src/minigames` relative to the working directory (`ctest` already sets that).
  - Setup: a socket-less party (`party_repository.CreateParty(true)`), a host and 2 players
    through `client_repository.CreateClient`, and `ToggleMiniGame` so only `rps_bracket` is
    enabled, with rounds = 1.
  - Build a `PartyPrepHostStartGame` message and call `game->process_input`.
  - Drive `GameLoop::run_due(t0 + k·5ms)`.
  - Assert the state order: PartyPrep → MiniGame → Leaderboard (its countdown 10 s, -1 never
    reported) → PartyPrep. Track the old `current_state()` pointers.
  - **Deletion check:** run under the ASan build. It flags any use of a deleted state, and tests
    exercise `~Game` at the end.
  - Also assert: a host skip during the Leaderboard switches the state right after
    `process_input`, and a paused Leaderboard doesn't advance and has no ticker
    (`GameLoop::timer_count()`).
- **Extend the existing resolution test:** a ticking state keeps `LOOP_RESOLUTION`, and a paused
  one drops to `IDLE_RESOLUTION`.

### Docs (2a)
Correct the `CLAUDE.md` lines this makes untrue:
- the GameState contract paragraph (`update`, `finished()` in `minigame.cpp`, `set_paused`);
- the schema system: `schemes/shared/` and `Message.timer`;
- the count "55 `.fbs` files" becomes 56.

### 2a checkpoint (fast, no full sweep)
- The Debug build compiles, and `./build/Tests` passes on plain and ASan.
- `npm run build:macos`, then `npm run type-check` (frontend) and `npm run check:minigames` pass.
- A **parallel ASan sweep, all 11 games, 2 loops.** The new risk is that every finished minigame is
  now deleted, so destructors that never ran in normal play now do. With Step 0 this takes minutes.
- Update the status tracker row for 2a.

---

## Phase 2b: the MiniGame lifecycle base, 11 migrations, delete ThreadTimer

### New building blocks
- **`backend/src/util/random.h`**, namespace `pp`:
  - `rng()`: a process-wide `std::mt19937`, seeded once from `random_device`;
  - `seed(uint32_t)`;
  - `random_int(lo, hi)` (inclusive), `random_unit()`, `random_float(lo, hi)`,
    `random_normal(mean, sd)` (Box–Muller), and `shuffle(first, last)` (Fisher–Yates);
  - `sample(...)` only if Unscrambled needs it; otherwise shuffle and take the first *n*.

  **All of these work from raw `mt19937` output and never use `std::*_distribution` or
  `std::shuffle`/`std::sample`.** Those algorithms differ between libc++ (macOS) and libstdc++ (the
  Alpine image), so the same seed would give different games on each platform. 2c relies on this.
  **Session tokens keep `std::random_device`** (`client.cpp:55`): a seedable game RNG would make
  them predictable, and repeat them when a scenario reseeds.
- **`backend/src/util/ranking.h`:** `rank_by(items, client_of, better)`, exactly as in
  Recommendation C. It uses `std::stable_sort` and standard competition ranking ("1224").
- **`Game::clock_ms()`:** `int64_t`, `steady_clock` in ms. 2c adds the virtual-clock override.

### `MiniGame` (`minigames/minigame.h/.cpp`)
Recommendation C's interface, with these details fixed:
- **Constructor and stage:**
  - `MiniGame(Game*, int tick_interval = DEFAULT_TICK_INTERVAL)`;
  - `MiniGameStage stage_`;
  - `int intro_since_send`, `int linger_left`.
- **`start()` final:** set stage INTRODUCTION, `countdown.start(introduction_duration)`, and send the
  intro **right away** with 7000. Today the first intro goes out at 6500, after 500 ms.
- **`tick(dt)` final:**
  - **INTRODUCTION:** if the countdown expired, set PLAYING, `countdown.stop()`, call `on_start()`
    and return. There's no `on_tick` on that step, as today. Otherwise add `dt` to
    `intro_since_send`; at ≥ 500, send the intro with `countdown.remaining()` and subtract 500.
  - **PLAYING:** `on_tick(dt)`.
  - **ENDING:** `linger_left -= dt`; at ≤ 0, `enter_result()`. There's **no `on_tick`** during the
    linger, which matches today: HighwayHustle and MarbleMania clear their game timer before the
    delayed `start_result`.
  - **RESULT:** `if (countdown.expired()) finished();`
- **`end_game(int linger = 0)`:** only acts in PLAYING (idempotent).
  - With a linger: set ENDING, `countdown.stop()`, `linger_left = linger`.
  - Without one: `enter_result()`, which does `countdown.start(result_duration)` and then
    `send_results()`.
- **`process_input(const Message*)` final:** forwards `MessageType_MiniGame` to the game **only in
  PLAYING**. This is a deliberate behaviour change. It removes input during the intro, the linger
  and the result screen. No game needs input there, and that input caused bugs (CrazyCounting and
  Unscrambled took input during the intro or the result).
- **`client_resumed` default:** in INTRODUCTION, resend the intro to that client; in RESULT, call
  `send_results()`. A game that overrides it calls the base.
- **`on_pause_changed(bool)`:** the 2a hook. It **replaces the plan's `on_resumed()`**, so there is
  one hook instead of two. Record that as a naming deviation.
- **`host()`** returns `game->party->host`. **`players()`** returns the non-host clients from
  `get_clients()`.
- **`send<T>(filter, builder, Offset<T>)`:** a header template that computes
  `GameStatePayloadTraits<T>::enum_value` and `tag - 1`, then calls a non-template
  `send_payload(filter, builder, GameStateType, GameStatePayload, Offset<void>)` in `minigame.cpp`.
  That function creates the camel-case name and the wrapper, then calls `send_gamestate`.
  - **Why a non-template helper:** `Game`/`Party` are incomplete in `minigame.h`, and two-phase
    lookup would reject `game->party->…` in the template body.
  - The intro send uses `send<MiniGameIntroductionPayload>`.
- **Delete:**
  - `start_introduction`, `start_minigame`, `start_result`, `pause`, `resume`, `update`,
    `update_interval`;
  - `ThreadTimer timer`, `introduction_time` and `send_minigame_introduction`.

### Migration recipe (all 11 games)
Recommendation C steps 1–9, plus these concrete rules from the code read:
1. **Delete** the game's timer members, intro functions, `pause`/`resume`, and the timer clears in
   the destructor. Keep destructors that delete maps or targets.
2. **Declare the tick** in the constructor: `: MiniGame(game, N)`. Delete `update_interval`
   writes, plus BusinessBailout's shadowed `introduction_time` and RPS's shadowed
   `const update_interval`.
3. **Ending:**
   - `start_minigame()` becomes `on_start()`, and `update(dt)` becomes `on_tick(dt)`;
   - `X_timer.clear(); start_result();` becomes `end_game(); return;`;
   - `start_result()` minus its `setTimeout` becomes `send_results()`;
   - set `result_duration`.
4. **Host lookups:** loops over `get_clients()`, including the ones in **constructors**, become
   `host()` at the point of use. Constructors run at queue-fill time, so today the host can be stale.
   `host->client_id` dereferences get a null guard.
5. **Never insert on input:** `players[from]` / `players[from->client_id]` in `process_input`
   becomes a `find`, and unknown senders are ignored. Affected:
   - BusinessBailout `:226`;
   - CrazyCounting `:164`;
   - LaunchParty `:147`;
   - RightOnTime `:206`;
   - Unscrambled `:207`;
   - MemoryMixer `:473`. In MemoryMixer, the insert creates a `client_id = -1` entry, whose later
     `client_repository[-1]` inserts a phantom `Client` with `party=nullptr` and crashes
     `get_clients()`.
6. **`client_repository[...]` goes:**
   - CrazyCounting `:97,125,247,249`;
   - MemoryMixer `:213,217,220,326,391,523,525`.

   Store `Client*` in the player struct, use `player.client->name`, or use the iterated `client`.
7. **Ranking:** `getMinigameResult` becomes `rank_by` with the comparators in Recommendation C's
   table, except MarbleMania (map placements) and RPS (bracket stack, destructive, called once by
   `state_finished`).
   - **MemoryMixer keeps today's tie meaning:** `finished_round` descending, then `submitted_time`
     ascending, with the `rand()` dropped. Its dead correct/wrong split goes.
8. **Results sent once:** TeambasedPong (`:296` loop) and HighwayHustle (`:175` +
   per-player calls) call a broadcasting `send_result_data` N+1 times. `send_results()` broadcasts
   once.
9. **Randomness goes through `pp::`:**
   - every `std::rand`, `random_device`, `mt19937` and `default_random_engine` in the minigames,
     maps, entities, `wander.cpp:31`, `obstacle_entity.h:16` and `word_combinations.h:145`;
   - MarbleMania's `time(nullptr) ^ rand()` seed becomes a `pp::rng()()` draw;
   - `game.cpp:34-36` shuffle and `party.cpp:119` party id;
   - **Delete:** `srand(std::time(0))` (`main.cpp:10`) and the dead `PartySettings::GetRandomMiniGame`.
10. **Clock reads go through `game->clock_ms()`:**
    - LaunchParty `:90,108,156,167`: `reaction_time` becomes `int64_t` ms;
    - MemoryMixer `submitted_time` (`player.h:18`, `cpp:476`);
    - CrazyCounting `last_changed`: pass `now` into the player methods.

    **Delete** BusinessBailout's unused `minigame_start_time` (`:120`).
11. **`send<T>`** is adopted only by the 5 non-round games (BusinessBailout, CrazyCounting,
    HighwayHustle, MarbleMania, RPS). That fixes CrazyCounting's wrong tag (`:155-156`). The round
    games keep their sends until Phase 3.
12. **Countdown rule:**
    - Where a non-round game already counts a single public remaining-time down by `dt`, the
      `countdown` *replaces* that variable, and the payload fields read `countdown.remaining()`.
    - Round games **keep their own phase variables**, because Phase 3 rewrites them. They only call
      `countdown.start`/`start_hidden`/`stop` at each phase entry, for `Message.timer`.

### Per-game specifics

| Game | Tick | result | End | Countdown | Specific |
|---|---|---|---|---|---|
| business_bailout | 100 | 10 s | `end_game()` at `time >= minigame_time` | `stop()` (the crash point is secret) | keep its own `time`: `speed_multiplier` sub-steps make it run faster than wall time; guard `host` in `send_results` |
| crazy_counting | 32 | 5 s | `end_game()` when the countdown expires or all submitted | replaces `remaining_time` (30 s) | union tag fixed by `send<T>`; `rank_by` fixes the invalid comparator + OOB `:244`; keep player updates at 1/s |
| highway_hustle | 33 | 5 s | extra map update + sends, then `end_game(1 SECONDS)` | `stop()` | keep 33: `speed *= 1.0011f` is per tick |
| marble_mania | 50 | 5 s | `end_game(2 SECONDS)` on FINISHED | replaces `placementTimeLeft` (15 s, sent as `countdown.remaining()/1000.f`); `stop()` at `StartPhysicsSimulation` | `on_pause_changed(false)` and `client_resumed(host)` set `sended_obstacles = false` (also fixes a reconnecting host never getting obstacles) |
| rps_bracket | 500 | 5 s | `end_game()` when `matches[0].winner` (the rest of that tick stays as today) | `stop()` | `< 2` players in `on_start`: `end_game()`. Today it was an immediate `finished()`, now a 5 s empty result: accepted |
| launch_party | 100 | 10 s | `end_game()` after the real round | at each phase entry: lights `start(4 s)`, wait `start_hidden(wait)`, green `start(5 s)`, practice result `start(5 s)` | the practice round's 5 s result wait becomes an on_tick sub-phase (was `result_timer` → `start_minigame()`); keep its variables (3c rewrites); the pause bug (intro never paused, `:30-42`) is gone with the base |
| right_on_time | 100 | 5 s | `end_game()` at round 4 | play `stop()` (hidden), round result `start(5 s)` | keep 100 (`(time+500) % 1000` relies on it); `resume()` resend bug deleted with `resume()` |
| unscrambled | 100 | 5 s | `end_game()` at `round == max_rounds + 1` | round `start(20 s)`, round result `start(5 s)` | keep `time` (`time % 2 SECONDS`, all-submitted sets `time = 0`) |
| memory_mixer | 300 | 5 s | `end_game()` where `start_next_round` called `start_result` | memorise `start(15 s)`, guess `start(10 s)`, round-result wait `start(5 s)` | Phase 1's wait countdown stays (3b replaces it) |
| shell_shuffle | 50 | 6 s | `end_game()` in `process_round_end` | reveal `start(4 s)`, shuffle `stop()`, guess `start(8 s)`, round result `start(4 s)` | its member `mt19937` + distributions become `pp::` |
| teambased_pong | 33 | 6 s | `end_game()` when ≤ 1 active after the round result | prep `start(5 s)`, play `start(60 s)`, round result `start(3 s)` | intro-after-start bug gone with the base; results sent once |

### Finish
- Delete `util/thread_timer.h`.
- `GameLoop`'s registry stays: it now only holds Game tickers.
- Port `tests/game-loop-test.cpp`'s ThreadTimer cases to `GameLoop::add`/`remove`:
  one-shot, interval, catch-up cap, remove-then-add (the zombie regression), and resolution.
- Banner at the top of `.claude/skills/create-minigame-backend/SKILL.md`: "lifecycle changed —
  follow docs/archive/backend-infrastructure-plan.md".
- `CLAUDE.md`:
  - Threading: no `ThreadTimer`, and no "`.clear()` every timer";
  - the GameState/MiniGame contract: stages, hooks, `send<T>`, `rank_by`, `pp::rng()`,
    `clock_ms()`.
- Plan doc:
  - status rows for 2a/2b, with deviations: `on_pause_changed` instead of `on_resumed`, input
    only in PLAYING, never inserting on input, the RPS 5 s empty result, Step 0;
  - an "Appendix: Phase 2 results" with the sweep numbers.

### Tests (2b)
- **`ranking-test.cpp`:** ties give "1224", `stable_sort` keeps insertion order, and a single item
  ranks 1.
- **`union-tag-test.cpp`:** for v in `1..GameStatePayload_MAX`,
  `EnumNameGameStateType(v-1) + "Payload" == EnumNameGameStatePayload(v)`.
- **`random-test.cpp`:** the same seed gives the same sequence; `random_int` stays in bounds; the
  shuffle is a permutation.
- **`minigame-stage-test.cpp`:** a test-only `MiniGame` subclass, ticked directly. It checks:
  - INTRO → PLAYING after 7 s, with `on_start` called once;
  - `end_game(1000)` → ENDING (no `on_tick`) → RESULT, with the countdown at `result_duration`;
  - `end_game` is idempotent;
  - input is dropped outside PLAYING.
- **`minigame-idle-test.cpp`:** for every one of the 11 games:
  - Setup: enable only that game, 1 round, host + 4 socket-less players (2 for the min-2 games).
    Start, then drive `GameLoop::run_due` in 5 ms virtual steps until PartyPrep is back, with a
    virtual cap of about 10 min.
  - Assert the stage/state order and that no state ever leaks a ticker.
  - BusinessBailout: `countdown.public_time_left() == -1` throughout PLAYING.
  - This catches stage-machine hangs in seconds, instead of waiting for the sweep.
  - If a game can't end with idle players (HighwayHustle may not), give it a scripted joystick
    input or exclude it with a comment. 2c replaces this with real scenarios.

### Implementation notes (2b, 2026-12-11)
The base, building blocks, tests and docs were written first. The 11 migrations then ran as 4
parallel subagents (3/3/3/2 games), each briefed with this recipe and forbidden from touching files
outside its game directories. The first full build compiled, and every test passed. Deviations
from the text above:
- **`Game::clock_ms()` reads `GameLoop::wake_time()`.** That's still `steady_clock` in live
  play, but tests on virtual time (`set_test_now`, `run_due(t)`) drive it too. 2c may not need a
  separate virtual-clock override.
- **`GameLoop::remaining()` is deleted.** Its only user was `ThreadTimer::pause`.
  `game-loop-test.cpp`'s pause case went with it; the other cases now use `add`/`remove` directly.
- **Unscrambled:** `process_input` also requires the guessing phase and `round <= max_rounds`.
  Without that, input on the 100 ms "round 5" tick read `round_target[4]` out of bounds, and late
  taps during the round result still scored and were charged twice.
- **MemoryMixer:** players are stable-sorted by `submitted_time` first, then ranked by
  `finished_round` descending. Placements tie on `finished_round` alone, as before; submit time
  only orders the list within a tie. `countdown.stop()` during its one-tick answer reveal.
- **MarbleMania:**
  - The map seed is removed (the `MarbleManiaMap` parameter, `mapSeed_`, the generator's seed and
    its `random_device` fallback). The generator draws from `pp::rng()` directly, so `pp::seed()`
    reproduces the map.
  - The rotation range stays at the effective ±0.4. `SetMaxTilt(0.35)` never reached the old
    distribution; the quirk is kept, with a comment.
  - Results are broadcast to everyone; before, they went only to the host and marble owners.
- **ShellShuffle:** the countdown uses each phase's real length. Reveal drops to 3 s from round 5,
  and guess loses 200 ms per round, down to 4 s. The table's fixed 4 s/8 s only applies to round 1.
- **HighwayHustle:** survivors get their final score in `on_tick` right before
  `end_game(1 SECONDS)`, not in the result send, so `send_results()` has no side effects.
- **LaunchParty:** the practice result is phase 3 of `on_tick`. Input there is ignored, because
  every player already has a time.
- **CrazyCounting:**
  - Random draws happen one per statement, in a fixed order (the entity constructor and
    `wander.cpp`). Argument evaluation order differs between clang and gcc, so the same seed would
    otherwise give different games.
  - `CrazyCounting_Player` and `MemoryMixer_Player` lost their default constructors, so a
    `players[...]` insert no longer compiles.
- **Input null checks** in RightOnTime and MemoryMixer.
- `PartySettings::GetRandomMiniGame` and `srand` are deleted, as planned. So are the unused
  `TeambasedPong_Player::operator<` and the global `less` template in `crazycounting_player.h`.

**Fixed after the migration (2026-12-11, owner-approved follow-up): dangling `Client*` after the
15 s reconnect grace.** BusinessBailout, RPSBracket, RightOnTime, Unscrambled, ShellShuffle and
TeambasedPong kept a removed player's `Client*` and ignored `clients_changed`, so their sends and
`getMinigameResult` read freed memory. It's fixed centrally:
- `ClientRepository::RemoveClient` now marks the client `removed`: hidden from `Get`/`Find`, so
  from `get_clients()`, sends, resume and the sweep. `PartyRepository::RemoveParty` frees it, with
  every other client of the party, through `ReleaseParty`. `contains` still counts it, so its id
  isn't reused. `operator[]` is deleted.
- RPSBracket: a removed player forfeits their match at once. Before, a coin flip against an idle
  opponent could let them knock out a real player.
- Unscrambled's per-player send looked the player up with `players[party->get_client(id)]`. For a
  removed player that inserted a null key, and the next loop dereferenced it. It now takes the
  `Client*`.
- New `tests/player-removed-test.cpp` removes a player mid-game in all 11 games. Before the fix,
  ASan reported heap-use-after-free in BusinessBailout, RPS, RightOnTime and TeambasedPong; after
  it, all 51 cases are clean (15 repeated runs).

**Found, not fixed** (outside a mechanical migration):
- `CrazyCounting_Entity` leaks its `EntityBehaviour` (and that its `WallAvoidance`).
- BusinessBailout: a bail at path value 0 counts as "not bailed", so that player can bail again.
- CrazyCounting and RPS use input payloads without a null check.
- HighwayHustle's `create_obstacle` recurses until a lane is free. With all 6 lanes blocked at the
  spawn point (only plausible late in a fast game), the stack overflows.
- MarbleMania's `computeFinalPlacements_` uses `std::sort`, so exact float ties could order
  differently on libc++ and libstdc++ (2c determinism).
- A client that resumes during a round result (RightOnTime, LaunchParty's practice result) gets
  nothing resent, as before. Phase 3's round template resends round results.

---

## Verification (end of 2b: the one full run)
1. `cmake --build build` (Debug) and `./build/Tests`, also built under ASan.
2. `npm run check:minigames`.
3. **Parallel sweep:**
   - TSan and ASan at the same time, 11 games × 2 loops;
   - then the ASan host-leave stress run (`CHAOS_ARGS="--players 4 --loops 10 --host-leave every --leave-window 12"`).

   **Targets:**
   - TSan 0;
   - ASan **0**: crazy_counting's out-of-bounds read is now fixed;
   - UBSan only the known 8 misaligned reads;
   - 11/11 games reach the leaderboard;
   - `end_party` logs 0 timers left.
4. **`docker build backend/`** (Alpine gcc, Release): catches code that only compiles on clang.
   Then one chaos game with a host leave against the image.
5. **Manual (owner):** host + 2 phones for a couple of games. The intro now appears immediately,
   the leaderboard countdown is unchanged, and pause/resume holds in every stage.

## Suggested session split
- **Session A:** Step 0 + 2a + the 2a checkpoint.
- **Session B:** 2b. The base changes break all 11 games at once, so migrate all 11 before the
  first build. The migrations are independent, so a long session can fan them out to 3–4
  subagents, 3 games each, with the base and this recipe as the brief. Then build, run the tests,
  and do the full verification.
