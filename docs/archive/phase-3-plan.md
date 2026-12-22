# Phase 3 (3a + 3b + 3c): the round template and the six round-game conversions

> **Completed** (archived 2026-12-21), with phase 3 of `docs/archive/backend-infrastructure-plan.md`. Kept for reference. Its open frontend follow-ups moved to the frontend fix plan's "Open, not planned" list, now `docs/backlog.md`.

## Context

`docs/archive/backend-infrastructure-plan.md` is the source of truth (Recommendations D and E, "Scenario
baseline"). Phases 0–2c are done: single-threaded loop, fixed ticks + `Countdown`, the `MiniGame`
lifecycle base, deterministic scenarios. Six games still run a hand-written round loop inside
`on_tick` (RightOnTime, Unscrambled, LaunchParty, ShellShuffle, MemoryMixer, TeambasedPong) and still
build their `MiniGamePayloadType` wrappers by hand. Phase 3 adds `RoundMiniGame<Player>`, converts
all six to it and to `send<T>`, and turns LaunchParty into 2 summed scored rounds.

**Decisions in this planning session (owner, 2026-12-12):**
- **3a, 3b and 3c are planned together** (as 2a+2b were). The template is the one shared thing, and
  only 3b/3c show what it needs: sub-phases that share the countdown, elimination, hidden
  countdowns, data that lasts across rounds, random draws before round 1.
- **Implementation in 2 sessions:** Session 1 = template + wire fields + 3a (RightOnTime,
  Unscrambled) + 3c (LaunchParty). Session 2 = 3b (ShellShuffle, MemoryMixer, TeambasedPong) + the
  full end-of-phase sweep.
- **`round`/`max_rounds` stay on `MiniGamePayloadType`, as planned, plus a frontend helper.** The
  owner allows frontend changes that improve the project. The plan said the field is "additive,
  frontend only regenerates", but flatc's TS `createMiniGamePayloadType(...)` takes every field
  positionally, and 11 call sites (9 PlayerViews and 2 in `joystickMessageBuilder.ts`) plus the
  chaos client (`protocol.mts:187`) would stop compiling. This is the same trap 2a hit with
  `Message.timer`. The fix: one `buildMiniGamePayload` helper (start/add/end, tag derived from the
  type) replaces all of those calls. Why this beats putting the fields on `Message` next to
  `timer`:
  - **Right place.** A minigame round is minigame data. `Message` is the envelope for every message
    type, and the protocol already uses "rounds" for the party (`PartyPrepPayloadType.number_of_rounds`,
    the number of minigames), so a bare `Message.round` would be ambiguous.
  - **Right reader.** Minigame views receive only the wrapper (`update(data: MiniGamePayloadType)`),
    so "round X/N" can be read as `data.round()`, with no new GameManager plumbing.
  - **The frontend change is a cleanup in its own right.** It removes ~10 duplicated lines per
    PlayerView, protects the wrapper from the next added field, and the derived tag mirrors the
    backend's `send<T>` and the chaos client's `miniGameInput`. All 11 current pairs are correct,
    so deriving changes no behaviour.
  - **Possible later use:** phones could echo the round in their input, so the server drops a late
    tap that belongs to the previous round. Not part of Phase 3.

**Done in the planning session:** this file was saved as `docs/archive/phase-3-plan.md`; the 3a/3b/3c rows of
the status tracker point at it; and Recommendation D's "Wire fields" paragraph notes the TS
correction. Each session ends by adding an "Implementation notes" section here (deviations, bugs
found but not fixed), as `docs/archive/phase-2ab-plan.md` does, and by updating its tracker rows.

---

## Shared: `backend/src/minigames/round_minigame.h` (header-only template)

Refinements to the Recommendation D sketch are marked **(new)**.

```cpp
struct RoundPlayer {
    explicit RoundPlayer(Client* c) : client(c) {}   // (new) no default ctor: players[...] can't insert
    Client* client;
    bool submitted = false;          // reset for active players at every round start
    bool eliminated = false;
    int eliminated_in_round = 0;     // 0 = never
};
// A game's player: struct X : RoundPlayer { using RoundPlayer::RoundPlayer; int score = 0; ... };

enum class RoundStage : std::uint8_t { PLAYING, ROUND_RESULT };

template <typename Player>
class RoundMiniGame : public MiniGame {
    static_assert(std::is_base_of_v<RoundPlayer, Player>);
public:
    using MiniGame::MiniGame;                                   // RoundMiniGame(game, tick)
    int round_number() const final { return current_round; }
    int max_round_count() const final { return max_rounds; }    // (new) MiniGame virtual, 0 default
    std::vector<std::pair<Client*, int>> getMinigameResult() override; // (new) not final: MemoryMixer pre-sorts
    void clients_changed(int client_id, bool joined) override;  // leave: erase; games extend, call base
    void client_resumed(Client* c) override;                    // base first; ROUND_RESULT: send_round_result()
protected:
    // config, set in the constructor
    int max_rounds = 0;                    // 0 = elimination decides
    int round_result_duration = 5 SECONDS;
    bool elimination = false;              // also ends when active <= 1
    bool end_round_when_all_submitted = true;
    bool end_round_on_timeout = true;      // false when the game's sub-phases also use `countdown`

    std::map<int, Player> players;         // client_id → player (same iteration order as ClientIdLess)
    int current_round = 0;
    RoundStage round_stage = RoundStage::PLAYING;

    virtual void on_round_start(int round) = 0;   // reset per-round data, draw, start countdown; may send
    virtual void on_round_tick(int dt) {}         // PLAYING only; may call end_round()
    virtual void process_round_input(const MiniGamePayloadType*, Client* from) = 0; // (new) PLAYING only
    virtual void on_round_end(int round) = 0;     // scoring, eliminate(); store what the round result shows
    virtual void send_round_result() = 0;         // on entering ROUND_RESULT, and again on a resume
    virtual bool ranks_before(const Player& a, const Player& b) const = 0;

    void end_round();                       // PLAYING → ROUND_RESULT; idempotent; no-op outside MiniGame PLAYING
    Player* find_player(const Client* c);   // never inserts; nullptr for host / late joiner / removed
    void submit(Player& p);                 // p.submitted = true
    void eliminate(Player& p);              // once: eliminated, eliminated_in_round = current_round
    int active_player_count() const;
    bool all_active_submitted() const;
    bool is_last_round() const;             // (max_rounds && round >= max_rounds) || (elimination && active <= 1)

    void on_start() final;                  // register MiniGame::players(), start round 1
    void on_tick(int dt) final;
    void process_input(const MiniGamePayloadType*, Client*) final;   // (new) drops input in ROUND_RESULT
};
```

**Flow** (everything in one tick, no extra state):
- `start_round()`: `++current_round`, `round_stage = PLAYING`, reset `submitted` for active
  players, `on_round_start(current_round)`. **`on_round_tick` is not called on the tick a round
  starts.** All six games already work this way (both on the `on_start` tick and after a round
  result), so scenario anchors and tick counts stay put.
- PLAYING tick: `on_round_tick(dt)`. If it ended the round (or the game), return. Otherwise
  `end_round()` when (`end_round_when_all_submitted && all_active_submitted()`) or
  (`end_round_on_timeout && countdown.expired()`).
- `end_round()`: `on_round_end(round)`, `round_stage = ROUND_RESULT`,
  `countdown.start(round_result_duration)` **before** `send_round_result()`, so its frame carries
  the timer.
- ROUND_RESULT tick: on `countdown.expired()`, `is_last_round() ? end_game() : start_round()`. This
  is checked at expiry, so a removal during the round result counts.
- No per-tick hook in ROUND_RESULT. ShellShuffle's and Pong's per-tick resends there only existed
  for resumes, which `client_resumed` now covers.
- `getMinigameResult()` default: `rank_by` over `players` in map order with `ranks_before`.

**Wire: `MiniGamePayloadType.round` / `.max_rounds`** (Recommendation D, as planned).
- `schemes/builder.sh`: after `gamestatepayload: GameStatePayload;`, emit `round: short;` and
  `max_rounds: short;` (default 0 = none/unlimited; 0/0 isn't written to the buffer), with a
  comment saying to build the wrapper through the helpers.
- `MiniGame` gets `virtual int max_round_count() const { return 0; }`, next to `round_number()`.
- `wrap_minigame_payload<T>(builder, minigame, payload, int round = 0, int max_rounds = 0)`
  (`minigame.h:24`) passes them to `CreateMiniGamePayloadType`, whose new trailing C++ params are
  defaulted. `MiniGame::send<T>` passes `round_number()`/`max_round_count()`. The scenarios' bot
  input keeps 0/0. Once the six games use `send<T>`, every round-game frame carries them, the intro
  included (round 0).
- **Frontend helper** `buildMiniGamePayload(builder, minigame: string, type: GameStateType, payload)`
  in `frontend/src/util/flatbufferMessageBuilder.ts`, next to `buildMessage`:
  - it creates the name string, then start/add/end, so new wrapper fields never break callers;
  - it derives the tag from the type by name (`` `${GameStateType[type]}Payload` ``, throwing if
    missing), as the chaos client's `miniGameInput` already does.

  Replace the 11 `createMiniGamePayloadType` calls with it: the 9 PlayerViews (`rightOnTime`,
  `launchParty`, `businessBailout`, `crazyCounting`, `memoryMixer`, `unscrambled`, `marbleMania`,
  `rpsBracket`, `shellShuffle`) and both `joystickMessageBuilder.ts` functions. Drop imports that
  become unused (`GameStatePayload`, marbleMania's `MiniGamePayloadTypeBuilder` alias). After the
  regen, the old 7-param create makes `type-check` flag any site that was missed.
- Chaos client `protocol.mts` `miniGameInput`: start/add/end instead of the positional create (it
  imports the generated code directly, not `@/util`).

**Rules every conversion follows:**
- Every send goes through `send<T>`; no hand-built wrappers stay in the six games.
- Look players up with `find_player()`. Never `players[...]`: it no longer compiles, and today's
  `players[...]` in LaunchParty `send_player_data` and Pong `send_host_update` can insert.
- **Keep the order of every `pp::` draw** (the constructor, then each round start) and iterate
  players in `client_id` order. The scenarios depend on it, Pong's physics placements most of all.
- Keep the scenario accessors: `current_target()`, `correct_guess()`, `is_target_cell()`,
  `get_ball_position_index()`, `cup_count()`.
- Removed players are erased (planned). They drop out of the round and final result screens, which
  `update_leaderboard` already ignores.

---

## Session 1

### 3a RightOnTime (`right_on_time/`)
- `struct RightOnTimePlayer : RoundPlayer { std::array<int,3> diffs{}; int total_diff = 0; }`.
  `struct Target { int target; int fadeout; }; std::vector<Target> targets;`. The constructor
  draws in today's interleaved order: r1 target, r1 fadeout, r2 target, …
- Config: `max_rounds = 3`, `round_result_duration = 5 s`, defaults otherwise.
- `on_round_start`: `elapsed = 0; countdown.start_hidden(target + 10 s)`.
  `on_round_tick`: `elapsed += dt`, then send the play payload (`time = elapsed`, fadeout) to the
  host and the players.
- `process_round_input`: first submission wins, `diffs[r-1] = time - target`, `submit`.
- `on_round_end`: a non-submitter gets `diff = target`; `total_diff` = sum of `abs(diffs)`.
- `send_round_result`: host only, as today. `ranks_before`: `total_diff` ascending.
- **Intended changes:**
  - all-submitted is checked every tick (the `(time + 500) % 1000` check plus the 30 s jump goes);
  - the extra "round 4" tick before the results goes.
  - Delete the constructor's 100 ms justification comment; the 100 ms tick itself stays.

### 3a Unscrambled (`unscrambled/`)
- `struct UnscrambledPlayer : RoundPlayer { int score = 0, guess = -1, time_taken = 0, round_time_taken = 0; }`.
  Delete the game's own `max_rounds`, `current_phase` and `time`.
- Config: `max_rounds = 4`, `round_result_duration = 5 s`, `countdown.start(20 s)` public, timeout
  ends the round.
- `on_round_start`: `elapsed = 0`, `select_random_word()` (same draw position as today), reset
  `guess`/`round_time_taken`.
  `on_round_tick`: `elapsed += dt`; `unscramble_word_step()` when `elapsed % 2000 == 0` (the same
  ticks as today's `remaining % 2000`); send host and player payloads (`time = remaining`).
- Input: `score`, `guess`, `round_time_taken = elapsed`, `time_taken += elapsed`, `submit`.
  `on_round_end`: non-submitters get +20 s. Round result to everyone.
  `ranks_before`: score desc, then time_taken asc.
- **Intended change:** the round ends on the tick after the last submission (today it's one tick
  later). The `current_round <= max_rounds` input guard is now the template's job.

### 3c LaunchParty (`launch_party/`, Recommendation E)
- `struct LaunchPartyPlayer : RoundPlayer { std::array<int,2> times{}; int reaction = PENDING; int lag_time = 0; int total = 0; }`.
  `lag_time` persists across rounds, because the phone measures lag only once.
- Config: `max_rounds = 2`, `round_result_duration = 5 s`, `result_duration = 10 s`, tick 100,
  `end_round_on_timeout = false`, `end_round_when_all_submitted = true`. The round ending once
  everyone has pressed is new behaviour.
- Sub-phases `LIGHTS` (4 s, public, lights from elapsed) → `WAIT` (`pp::random_int(1500, 4000)`,
  drawn in `on_round_start`, `start_hidden`) → `GREEN` (5 s public; expiry → `end_round()`).
  The press, lag and false-start logic is today's (penalty 5 s + remaining wait; no press = 10 s).
  A press calls `submit`. From round 2 on, `on_round_start` sends `PlayerTime -10000` to every
  player, the UI reset today's real round does.
- `on_round_end`: fill no-press times, `times[r-1] = reaction`, `total += reaction`.
  `send_round_result`: `LaunchPartyResultPayload` with this round's times, listed by this round's
  time. `send_results`: the summed totals plus `round_times`. `ranks_before`: total ascending.
- Delete `practice_round`, `phase` and the practice `round_number()`; `pratice` is always `false`.
  Resume: override `client_resumed` (base first) to resend the current lights state while PLAYING.
- Schema: `round_times: [long];` appended to `FBLaunchPartyResultPair`
  (`schemes/minigamedata/LaunchParty/LaunchPartyResultPayload.fbs`). The frontend only reads this
  table, so it's additive.
- **Scenario rewrite** (`dev/scenarios/launch_party.cpp`), with an order that holds for every seed:
  - Ann presses at +8200 and Bob at +8600 in both rounds;
  - Cat false-starts at +2000 in round 1 and presses at +8600 in round 2;
  - Dan never presses.

  Then Ann < Bob (400 ms per round), Bob ≤ 6200 < Cat ≥ 7100, and Cat ≤ 12100 < Dan = 20000.
  Record the actual placements with `PP_SCENARIO_PRINT=1` and check they match this.

### Session 1 tests and docs
- **New `tests/round-minigame-test.cpp`:** a test-only `RoundProbe : RoundMiniGame<ProbePlayer>`,
  ticked directly like `StageProbe` in `minigame-stage-test.cpp`, on a `test-party.h` party. Cases:
  - `round_number()` changes on the round-start tick, with no `on_round_tick` on that tick;
  - fixed rounds end after `max_rounds` result screens;
  - the early end on all-submitted, the timeout end, and no timeout end when it's off;
  - elimination ends at ≤ 1 active, including all eliminated in one round;
  - input is dropped in ROUND_RESULT;
  - a removed player is erased, which can complete all-submitted;
  - a resume in ROUND_RESULT resends the round result;
  - `end_round` is idempotent.
- `tests/round-minigame-test.cpp` (or `union-tag-test.cpp`): a round game's frame wrapper carries
  `round`/`max_rounds` (fixed: 1..N / N; elimination: 1.. / 0); a non-round game's wrapper carries
  0/0.
- `CLAUDE.md`:
  - drop "the round games still pair the enums by hand until Phase 3";
  - rewrite the `round_number()` sentence as "a round game derives from
    `RoundMiniGame<Player>`" (the hooks, `max_rounds`/`elimination`, inputs timed from
    `round_number()`; `send<T>` stamps `round`/`max_rounds` into the wrapper);
  - in the frontend section, say a PlayerView builds its input wrapper with
    `buildMiniGamePayload`, never `MiniGamePayloadType.createMiniGamePayloadType`, and add it to
    Key File Locations.
  - Also fix the `create-minigame-frontend` skill if it shows the positional create.
- Add the "lifecycle changed" banner to the backend skill if it's missing.
- Update the 3a and 3c status rows.

### Session 1 verification
1. `npm run build:macos`, then `npm run type-check`, `lint:check` and `format:check` in
   `frontend/`, and `npm run check:minigames`.
2. `cmake --build build && ./build/Tests`:
   - `right_on_time_basic` and `unscrambled_basic` keep their placements;
   - `launch_party_basic` gives the intended placements;
   - the idle, player-removed and new round tests pass.

   Then the same on the ASan/UBSan build.
3. TSan + ASan chaos for the 3 games (`CHAOS_JOBS`, parallel ports).
4. `docker build backend/` (Alpine gcc, Release): the template must also compile on gcc.
5. Live: `PP_SCENARIO=launch_party_basic` (and the 3a scenarios) on the host page.
   **Owner:** LaunchParty on 2 phones: 2 rounds, a round result in between, no practice label.
   The phone input path changed in every PlayerView, so on a phone also play one button game
   (e.g. RightOnTime) and one joystick game (e.g. HighwayHustle): input still lands. The chaos
   client and scenarios don't go through the frontend helper.

### Implementation notes (Session 1, 2026-12-12)
Session 1 was done in the planning conversation, in one pass with no subagents. Deviations from
the text above:
- **`client_id_of(const Client*)`** is new (declared in `util/client_order.h`, defined in
  `client.cpp`). `round_minigame.h` can't dereference a `Client`, because of an include cycle:
  `client.h` → `party.h` → `game.h` → every minigame header → `round_minigame.h`. `find_player`
  looks players up by it.
- **Two more template helpers:**
  - `is_host_or_player(client)`, the send filter all three games use;
  - `player_list()`, const pointers in `client_id` order, for `rank_by` and the result payloads.
- **The template calls `countdown.stop()` right before `on_round_start`.** Without it, a game that
  starts no timer for its round would inherit the round result's expired countdown and end the
  round on its first tick. None of the three games does that today. A test covers it ("a round
  without its own timer").
- **The LaunchParty scenario differs from the plan's.** In the planned script Ann beats Bob in
  both rounds, so a game that scored only one round would still pass. In the new script, each
  round on its own gives a different order; only the sum gives Ann, Bob, Cat, Dan, for every
  seed. The reasoning is in the comment in `dev/scenarios/launch_party.cpp`.
- **`Scenario::any_seed`** is new. It marks a scenario whose inputs read the answers from the
  game, so its order holds whatever the seed. The new test case "Scenarios under other seeds"
  plays these with 5 more seeds: launch_party, right_on_time, unscrambled, memory_mixer,
  shell_shuffle and crazy_counting. A script that only passes for seed 2026 by luck fails there,
  and so does a game bug that only some draws hit.
- **Unscrambled round-result fix.** `FBUnscrambledRoundResultPair.submitted` was filled with the
  player's score, so any score above 0 read as "submitted". It now carries the real flag. The
  host view only prints this field.
- **LaunchParty `client_resumed`.** It calls the base first. During a round it then resends the
  current lights state to the resumed phone; during a round result, the template resends the
  round result.
- **Timing changes, as planned and as measured:**
  - In `right_on_time_basic`, rounds 2 and 3 start 500 ms earlier, because all-submitted is now
    checked on every tick. Its placements are unchanged.
  - In `unscrambled_basic`, the inputs land at the same times and the placements are unchanged.
  - In `launch_party_basic`, round 2 starts at 23200 ms.

Verification:
- **Backend tests.** `./build/Tests` passes 61/61 test cases on both the plain build and the
  ASan/UBSan build, with no sanitizer reports. New in this session:
  - `round-minigame-test.cpp`, 8 cases with 78 assertions: fixed rounds, the early end on
    all-submitted (on and off), `end_round_on_timeout` off, a round without its own timer,
    elimination (one player per round, and everyone in one round), a removed player, a resume
    during a round result, and the wrapper's `round`/`max_rounds`;
  - "Scenarios under other seeds", 90 assertions.
- **Frontend.** `type-check` has 0 errors; `lint:check` gives 21 warnings, the same as before;
  `format:check` is clean; `check:minigames` matches 11/11.
- **Chaos, TSan + ASan, for the three games:** TSan 0, ASan 0, and UBSan only the known 8. All
  games pass, with 0 timers left after every party end.
- **Docker.** `docker build backend/` (Alpine gcc, Release) compiles with no compiler warnings.
  One `launch_party` chaos run against the image (2 loops, a drop/resume, a host leave) passes.
- **Left for the owner:** step 5, the live `PP_SCENARIO` runs and the phone checks.

---

## Session 2: 3b (all three: `elimination = true`, `end_round_on_timeout = false`)

### ShellShuffle (`shell_shuffle/`)
- `struct ShellShufflePlayer : RoundPlayer { int guessed_cup = -1; bool was_correct = false; }`.
  Today's `finished_round` is derived: `eliminated ? eliminated_in_round : -1`. `rounds_survived`
  in the result payload is unchanged.
- `round_result_duration = 4 s`; all-guessed ends the round through the base (input only lands in
  GUESS).
- `on_round_start(r)`: `set_difficulty(r)` (it's stateful, so once per round, in order),
  `reset_cups()` (draws the ball), reset guesses, `start_reveal_phase()`. That's the same order as
  today's `on_start`/`start_next_round`.
- `on_round_tick`: REVEAL/SHUFFLE/GUESS as today; GUESS expiry → `end_round()`; host and player
  updates while still PLAYING. The wire phase reports `ROUND_RESULT` while
  `round_stage == ROUND_RESULT`.
- `on_round_end`: evaluate guesses and eliminate the wrong ones (no guess counts as wrong).
  `send_round_result`: host update (phase ROUND_RESULT, ball visible), the round result to the
  host, and all player updates. Today's round-ending tick sends exactly these.
- `ranks_before`: survivors first, then the later `eliminated_in_round` first.

### MemoryMixer (`memory_mixer/`)
- `MemoryMixer_Player` becomes `struct MemoryMixerPlayer : RoundPlayer { int submitted_x = -1, submitted_y = -1; int64_t submitted_time = 0; }`,
  converted in place. Re-taps still overwrite the pick. `finished_round` is derived:
  `eliminated ? eliminated_in_round - 1 : current_round`.
- `end_round_when_all_submitted = false`: all-submitted ends GUESS, then the one-tick highlight,
  then the game calls `end_round()`. Use `all_active_submitted()`, and `submit` on input.
  `round_result_duration = 5 s` replaces `round_result_time_left`.
- `on_round_start(r)`: `set_round_difficulty(r, active_player_count())`, `create_grid()` (draws),
  MEMORISE 15 s. On round 1, `active_player_count() == players.size()`, as today.
- `on_round_end`: today's `next_round()` scoring. Store the correct/wrong name lists as members.
  `send_round_result`: those lists to the host and the players, then the reset sends
  (`submitted_x/y = -1`, `send_player_submitted(false)`).
- `getMinigameResult` override: stable pre-sort by `submitted_time`, then
  `rank_by(finished_round desc)`, as today.
- Small fix: an eliminated player's tap is ignored.

### TeambasedPong (`teambased_pong/`)
- `TeambasedPong_Player` becomes `struct TeambasedPongPlayer : RoundPlayer { Team team = Team::SPECTATOR; int played_matches = 0; float joystick_y = 0; }`.
  `active_players` is derived from `players` (not eliminated, `client_id` order), which is the same
  vector today's `get_clients()`-built list holds, so `pp::shuffle` gives the same teams.
- `end_round_when_all_submitted = false`, `round_result_duration = 3 s`, tick 33.
- `on_round_start(r)`: `if (r == 1) prepare_next_round_teams();` (today's `on_start` draw, the
  same position), take the next teams, ROUND_PREP 5 s, `send_round_prep_update()`.
- `on_round_tick`:
  - ROUND_PREP: decrement and send; on expiry, create the map and start PLAYING with 60 s.
  - PLAYING: physics; on a score or at 60 s, set `last_round_winner`, then `end_round()`.
  - Keep each sub-phase's tick counts identical: the physics placements are recorded.
- `on_round_end`: winners `played_matches++`; losers become SPECTATOR and are eliminated (a tie
  eliminates every active player); if active > 1, `prepare_next_round_teams()`.
  `send_round_result`: as today, once.
- `clients_changed` override (base first): drop the client from the current and next team lists.
  `ranks_before`: `played_matches` descending.

### Session 2 verification (the end-of-Phase-3 run)
1. Build, `./build/Tests`, plain and ASan:
   - `shell_shuffle_basic` and `memory_mixer_basic` keep their placements;
   - `teambased_pong_basic` keeps its physics placements on macOS arm64. If it changes, the
     conversion moved a tick: find it, don't re-record.
2. `check:minigames`, then the full parallel TSan + ASan sweep (11 games × 2 loops) and the ASan
   host-leave stress. **Targets:** TSan 0, ASan 0, UBSan only the known 8, 11/11 games, 0 timers
   after every party end.
3. `docker build backend/` plus one chaos game with a host leave against the image.
4. Live `PP_SCENARIO` for the three games. **Owner:** host + 2 phones for one elimination game.
5. Update the 3b row, plus a short "Phase 3 results" appendix in the infra plan. Correct any
   `CLAUDE.md` lines the phase made untrue.

### Implementation notes (Session 2, 2026-12-14)
Session 2 started with a planning pass that traced the text above against the code, tick by tick.
The template, the schemas and the frontend needed **no change**. Every round start, sub-phase
transition and round-result end lands on the same tick as before:
- ShellShuffle: 50 ms ticks;
- MemoryMixer: 300 ms ticks, with 15000 → 50 ticks, 10000 → 34, 5000 → 17;
- TeambasedPong: 33 ms ticks, with 5000 → 152 and 3000 → 91. `Countdown` clamps at 0 and the
  games' own counters go negative, but both reach 0 on the same tick.

Then one implementation pass, with no subagents. Deviations from the text above:
- **Names.** The player structs keep the `X_Player` names (`ShellShuffle_Player`,
  `MemoryMixer_Player`, `TeambasedPong_Player`), following Session 1's `LaunchParty_Player`.
- **Deleted files.** `memorymixer_player.cpp` and `teambased_pong_player.cpp` were left empty and
  are deleted; their headers hold the structs. CMake globs at configure time, so re-run
  `cmake -S . -B <dir>` in each build folder.
- **Pong include cycle.** `teambased_pong_player.h` no longer includes `client.h`, because of the
  cycle `client.h` → `party.h` → `game.h` → the Pong header, the same one behind `client_id_of`. It
  includes `round_minigame.h` and the enums header. `teambased_pong_map.h` includes the enums header
  instead of the player header.
- **Phase-time counters kept.** Each game keeps its own counter (`remaining_time`,
  `remaining_round_time`) as the payload time and the transition trigger. `countdown.remaining()`
  clamps at 0, so it would change wire values, e.g. Pong's last round-prep frame carries −16.
- **Who gets each send is unchanged:**
  - Pong: round prep, round result and results to every client; player updates to every non-host
    client, late joiners included.
  - MemoryMixer: the grid to the host and the non-eliminated players.
  - ShellShuffle: player updates to every player in the game.

  The only change: payloads that used to be built once per client with identical bytes are built
  once. These are MemoryMixer's MEMORISE and HIGHLIGHT grids, its round result and its results.
- **ShellShuffle.**
  - When everyone has guessed, the round ends through the template. On that tick one more GUESS
    frame goes out before the round result, as in RightOnTime and Unscrambled.
  - `on_round_end` sets the wire phase to `ROUND_RESULT` and the payload time to 4000, as before.
- **MemoryMixer.**
  - `on_round_end` clears the picks (`submitted_x/y`). That's a state change, so it isn't in the
    resend hook.
  - The grid's names and per-cell counts still read the picks, not `submitted`, because an
    eliminated player keeps `submitted` from the round that eliminated them.
  - The grid's `players_left` is now the live `active_player_count()`. Before, it was a count taken
    at round end.
- **TeambasedPong (new):** the teams are redrawn at a round start if a removal emptied one.
  - Before, a removed player stayed in the game as an idle paddle, because `clients_changed` did
    nothing. Now the player is erased and dropped from the current and next team lists. A removal
    during the round result could then leave a team empty: it would face an empty paddle, or force
    a 60 s tie that eliminates both sides.
  - The extra draw only happens after a removal, so the scenario is unaffected.
  - `PongPhase::ROUND_RESULT` is gone (it was never on the wire).
- **Warnings.** Pong's three `client == client` self-comparison warnings went with its
  hand-built sends. MemoryMixer's one-case `switch` became an `if`, which removes its `-Wswitch`
  warning.

Behaviour changes, all planned:
- **Removed players.** ShellShuffle and Pong now erase a removed player too, so that player drops
  off their result screens. Before, ShellShuffle eliminated them for not guessing, and Pong kept
  them as an idle paddle.
- **MemoryMixer:** an eliminated player's tap is ignored.
- **Round-result sends.** All three games send the round result once, plus again on a resume,
  instead of every tick.
- **Wire fields.** Every frame carries `round`, with `max_rounds = 0`.

Found, not fixed (frontend):
- ShellShuffle's phone shows "Wrong! Eliminated in round N" again at every later round result,
  because it reads `was_correct`, which resets each round, not `eliminated`. This was already the
  case before.
- MemoryMixer's views append `wrongNames` on every round result, so a resend after a resume lists
  the names twice. It's harmless: the list is only read with `includes`.

Verification:
- **Scenarios.** `shell_shuffle_basic`, `memory_mixer_basic` and `teambased_pong_basic` print the
  same input trace as before the conversion (`PP_SCENARIO_PRINT=1`; the same absolute input times,
  so the same round starts) and the same placements. That includes Pong's recorded physics result:
  Dan 1, Cat 2, Ann 3, Bob 3. The frame digests changed, as expected: the frames now carry
  `round`/`max_rounds`, and some sends are batched.
- **Tests.** `./build/Tests` passes 61/61 on the plain build and on the ASan/UBSan build, with no
  sanitizer reports. That includes the idle and player-removed tests for the three games, and the
  5 other seeds for the `any_seed` scenarios.
- **`check:minigames`:** 11/11.
- **Chaos.** The parallel TSan + ASan sweep (11 games × 2 loops): TSan 0, ASan 0, UBSan the known
  8, 11/11 games, 0 timers left after all 44 party ends.
  - There were 94 slow wakes across both sweeps, against 17 in Phase 2; the worst was 54 ms.
  - They're spread over all 11 games, including those Phase 3 didn't touch, and most are in
    RightOnTime and Unscrambled. That points at machine load rather than this change. Slow wakes
    aren't a target.
- **ASan host-leave stress** (10 fresh parties per game, 110 host leaves): ASan 0, UBSan the known 8, 11/11 games, 0 timers left after all 121 party ends.
- **Docker.** `docker build backend/` (Alpine gcc, Release) compiles the three games with no
  compiler warnings. A chaos game with a host leave against the image passes for teambased_pong,
  shell_shuffle and memory_mixer, with 0 timers left.
- **Left for the owner:** the live `PP_SCENARIO` runs for the three games, and host + 2 phones for
  one elimination game.

## Out of scope (frontend follow-ups, record only)
- Views reading `data.round()`/`data.maxRounds()` for a "round X/N" display, and reading
  `Message.timer`. LaunchParty's host does this now; the other games don't yet.
- Phones echoing the round in their input, so stale cross-round taps can be dropped.
- ~~LaunchParty: a per-round breakdown from `round_times`; summed totals in [5000, 10000) still
  show the "false start" label.~~ **Done (2026-12-14, owner request after Session 2):**
  - `LaunchPartyResultPayload.is_final` is new (additive): the round result and the final result
    use the same payload, and the host titled both "Final Ranking", from the now-dead practice
    flag.
  - Host: the round result is "Round N results"; the final result is a table, a column per round
    from `round_times` plus the total.
  - Phone: this round's time on a round result, only the total on the final result. The practice
    UI is removed.
  - A total is shown as a plain number, so the "false start" label problem is gone.
- **Phone timers half a second early (fixed the same day).** The owner saw ShellShuffle's phone
  timer jump each second about 0.5 s before the host's.
  - `formatMilliseconds` (`util/funcs.ts`, used by `TimeComponent` on every phone) rounded to the
    nearest second. Every host countdown rounds up (`Math.ceil`).
  - Both screens get the same `time_left` on the same tick, so only the rounding differed.
  - It now rounds up too, which also fixes 59.5 s showing as `0:60`.
