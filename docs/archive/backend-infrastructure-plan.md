# People Party Backend — Infrastructure Plan

> **Completed** (archived 2026-12-21). Every phase is done; kept for reference. Its open frontend follow-ups moved to the frontend fix plan's "Open, not planned" list, now `docs/backlog.md`; the manual checks it left for the owner were settled.

*Created: 2026-12-02. Comes from a dedicated backend planning session. It covers the round-system
generalization, the timer rework, the thread-safety audit, the LaunchParty round conversion, and
one extra finding the owner approved (compile-time minigame registry).*

## How to use this document

Implement this plan **one phase at a time, each in its own fresh session**. At the start of a
session:

1. Read this whole file. It should be the only context you need.
2. In the status tracker below, find the next phase marked "Not started".
3. Implement only that phase.
4. Before ending the session, update that phase's row: its status, plus a short note on what was
   done, what's left, and any deviation from the plan and why. The next session then picks up
   cleanly.

The recommendations, decisions and rejected alternatives below were researched and decided on
purpose, some of them with the project owner (see "Decisions made with the owner"). Don't
re-litigate them from scratch unless new evidence really contradicts them. If it does, note the
change in the phase's row instead of quietly diverging.

**Every phase must leave the repo green:**
- the backend compiles;
- `npm run check:minigames` passes;
- if a `.fbs` file changed: schemas are regenerated (`npm run build:macos`/`build:nix`) and the
  frontend `type-check` passes. Every schema change in this plan is additive, so no frontend code
  should need to change unless the phase says otherwise;
- the Phase 0 chaos client passes for every minigame the phase touched;
- from 2c onwards, the `Tests` binary passes, including every minigame scenario;
- any lines of `CLAUDE.md` that the phase made untrue are corrected in the same session. A full
  docs rewrite only happens in Phase 5.

Don't commit unless the owner asks. Leave a clean, reviewable `git status`.

## Status tracker

| Phase | Work | Status | Notes |
|---|---|---|---|
| 0 | Testing tooling: a sanitizer build option, a revived doctest target, and a small chaos client (real sockets, random input). Record a TSan/ASan baseline of today's code | Done (2026-12-04) | `PP_SANITIZER` option, `Tests` target, `scripts/chaos-client/` (`npm run chaos`) and `sanitizer-run.sh` are in place. All 11 games play through on the plain, TSan and ASan builds. **Baseline:** 110 TSan races, present in every game. Host-leave mid-minigame gives a heap-use-after-free in `ThreadTimer` in all 11 games under ASan, and segfaulted the production Docker image in 8 of 10 runs. Details, commands and Phase 1 targets: "Appendix: Phase 0 baseline". **Deviations:** (1) all `src/` except `main.cpp` is a `PeopleParty-Core` OBJECT library linked by both binaries, so sources compile once; (2) the Dockerfile builds `--target PeopleParty-Backend`; (3) the baseline detail lives in the appendix, not this row; (4) extras: `--host-leave every`, `--leave-window`, `sanitizer-run.sh --summarize` and `caffeinate` (a sleeping Mac froze runs); (5) `CLAUDE.md` "Backend only" now runs the server from `backend/`, since run from `build/` the minigame scan is empty. |
| 1 | Single-threaded game loop: one `GameLoop` timer on the uWS loop drives a thread-free `ThreadTimer` (same API). Heartbeat, sweep and sends run on the loop. MemoryMixer's blocking `pause(int)` is removed | Done (2026-12-04) | `util/game_loop.h/.cpp`: one never-closed 5 ms uSockets timer dispatches a timer registry (a fresh id per arm, the callback copied before it runs, catch-up capped at 3, a log line for wakes over 10 ms). `ThreadTimer` is re-implemented on it: same API, no threads, `pause(int)` deleted. Sends are direct; every `defer` and the `server_loop` global are gone. `assert_loop_thread()` guards sends, `Game::process_input`, client create/remove and timer arming; `assert(!GameLoop::in_timer_callback())` guards `Party::stop_game`/`RemoveParty`. MemoryMixer's 5 s round-result sleep is a countdown in `update()`, so a host pause during it now holds. New `tests/game-loop-test.cpp` (7 cases, clean under ASan). **Every Phase 1 target is met:** TSan 0 reports (was 110), 0 ASan reports over 110 host leaves, the production image 0/10 crashes (was 8/10). Details: "Appendix: Phase 1 results". **Deviations:** (1) heartbeat and sweep are already `GameLoop::every` tasks (was 2b step 10; owner-approved), so the no-party-end assert needs no exemption for the sweep; (2) `server_loop` removed; (3) the asserts are plain `assert()` (owner-approved); since the Release follow-up they run in Debug builds only; (4) the backend skill's threading lines were corrected, since they told contributors to use the deleted `server_loop->defer`; (5) `end_party` logs the registered timer count. **Follow-ups (2026-12-08, owner request; the server runs on a Raspberry Pi):** (6) an idle cadence: the loop wakes every 5 ms only while a `ThreadTimer` is registered, otherwise every 1 s (Linux, idle: 198 → 1 wakes/s); (7) the production image is a Release build. See "Appendix: Phase 1 follow-ups". **Left for the owner:** the manual checks: LaunchParty reaction times on a real phone, and MemoryMixer's round result (~5 s, a host pause during it holds). |
| 2a | Tick and countdown core: fixed-step `Game::advance`, `Countdown`, `Message.timer` in the protocol, pending-transition state changes (finished states are no longer leaked). Leaderboard and PartyPrep migrated | Done (2026-12-11) | 2a and 2b were planned together in one session; the detailed plan, with per-game notes for 2b, is **`docs/archive/phase-2ab-plan.md`**. **Step 0 (owner request):** the backend reads `PP_PORT` (default 7899, so deploys are unchanged) and `sanitizer-run.sh` runs games in parallel (`CHAOS_JOBS`, `PORT_BASE`), each with its own backend and port. A TSan + ASan sweep of all 11 games takes about 2 minutes instead of about 20, and reproduces the Phase 1 results. **2a:** `util/countdown.h`; `GameState(game, tick_interval)` with `start()`/`tick()`/`countdown`, one `set_paused` base and a non-virtual `finished()` → `Game::state_finished`; `Game::advance` (fixed step, catch-up cap 3, backlog dropped) driven by a per-game ticker in `GameLoop`'s registry, so the idle cadence and the no-party-end-from-a-tick assert still apply; pending transitions at safe points delete the old state; Pause handled in `Game::process_input`; `schemes/shared/StateTimer.fbs` + `Message.timer`, stamped by `finish_message` in `party.cpp`; Leaderboard ticks at 1 s; PartyPrep doesn't tick and isn't pausable; `number_of_rounds++` on a skipped minigame removed (owner decision). Tests: `countdown-test`, `message-timer-test`, `game-flow-test` (19 cases, clean on ASan). **Checkpoint:** 11/11 games pass on TSan (0 reports) and ASan (only crazy_counting's known out-of-bounds read; 2b fixes it), and 0 timers are left after every party end. **Deviations:** (1) the TS for `Message` has no `createMessage` once it has a table field, so `frontend/src/util/flatbufferMessageBuilder.ts` and `scripts/chaos-client/protocol.mts` build messages with start/add/end (the only frontend edit); (2) `GameState::live_count()`, because LeakSanitizer doesn't run on Apple silicon; (3) `GameLoop::wake_time()` plus the test-only `set_test_now()`: timers count from the wake that armed them (two game-loop subcases changed to match); (4) `PartyPrep::start()` sends the settings *and* the lobby state; (5) `tests/test-party.h` (a socket-less party on virtual time). **Left for the owner:** a manual look at the leaderboard countdown and the return to the lobby on a real host screen. |
| 2b | `MiniGame` lifecycle base (introduction/playing/ending/result, `send<T>`, `rank_by`) and a mechanical migration of all 11 minigames. Delete `ThreadTimer` | Done (2026-12-11) | Implemented from **`docs/archive/phase-2ab-plan.md`** ("Phase 2b"; its "Implementation notes (2b)" list every deviation and the bugs found but not fixed). **Base:** `MiniGame(game, tick)` with stages INTRODUCTION → PLAYING → ENDING → RESULT driven by `tick()` (the intro is sent at once with 7000, then every 500 ms), hooks `on_start`/`on_tick`/`send_results`/`process_input`, `end_game(linger)`, `host()`/`players()`, `send<T>` (union tag and type derived from `T`). New `util/random.h` (`pp::`, raw `mt19937` output only), `util/ranking.h` (`rank_by`, "1224") and `Game::clock_ms()`. **Migrations:** all 11 games, each keeping today's tick. `ThreadTimer`, `GameLoop::remaining()`, `srand` and `PartySettings::GetRandomMiniGame` are deleted. Every `rand`/`random_device`/distribution/`std::shuffle`/`std::sample` in game code goes through `pp::`. Tests: `ranking`, `union-tag`, `random`, `minigame-stage` and `minigame-idle` (all 11 games played start to finish with idle players), with `game-loop-test` ported to `GameLoop::add`/`remove` (39 cases, clean on ASan). **Verification: every target met.** TSan 0, ASan **0** (crazy_counting's out-of-bounds read is fixed), UBSan the known 8, 11/11 games, 0 ASan reports over 110 host leaves, 0 timers left after all 187 party ends, and the Alpine gcc Release image builds and passes 11/11 with a host leave. Details: "Appendix: Phase 2 results". **Deviations:** (1) the 2a hook `on_pause_changed(bool)` instead of `on_resumed()`; (2) input reaches a game only in PLAYING (planned behaviour change); (3) never insert on input (planned); (4) RPS with fewer than 2 players shows a 5 s empty result (accepted); (5) `clock_ms()` reads `GameLoop::wake_time()`, so tests on virtual time drive it; (6) Unscrambled also gates input on its round phase, which fixes an out-of-bounds read; (7) MarbleMania's map seed parameter is gone, and the generator draws from `pp::rng()`; (8) ShellShuffle's countdown follows its shrinking phase lengths. **Left for the owner:** host + 2 phones for a couple of games: the intro now appears at once, the leaderboard countdown is unchanged, and pause/resume holds in every stage. **Follow-up (same day, owner-approved): removed players no longer leave dangling `Client*`.** `RemoveClient` hides the client, and `RemoveParty` frees it at party end (`ReleaseParty`). RPS forfeits a removed player's match. Unscrambled's null-key insert in its player send is fixed. New `player-removed-test` covers all 11 games under ASan. See the phase-2ab notes. |
| 2c | Backend-side scenarios: `ScenarioDirector`, scripted bot clients, a virtual game clock, `PP_SCENARIO` live mode, a headless doctest runner, and one scenario per minigame with expected placements | Done (2026-12-12) | Planned in its own session (owner decisions below). **Determinism first:** every `Client*`-keyed map (6 games plus the leaderboards) takes `ClientIdLess` (new `util/client_order.h`). Pointer order is heap-address order, so the same seed could play a different game; MarbleMania's marble separation and teleports ran in that order. MarbleMania's final placements use `std::stable_sort`. **New in `backend/src/dev/`:** `scenario.h` (`Scenario`, `ScenarioInput{player, round, at, build, times}`, `ScenarioContext`, `build_payload<T>`, joystick helpers); `scenario_director.h/.cpp`, owned by `Game`. The director adds the bots (`Client::scripted`), pins the settings to the game and 1 round, and calls `pp::seed` at queue fill, right before the constructors. Before each tick it sends the bot inputs due by that tick's end through `Game::deliver_input`, with `clock_ms()` at each input's exact time. After the tick it records the anchors: PLAYING start, and each round's start from `MiniGame::round_number()`. `Game::clock_ms()` is its virtual clock, which moves only with ticks. `scenarios/` holds one file per game plus the table. **Core hooks:** `Game::attach_scenario`/`scenario()`/`deliver_input` (`process_input` = deliver + transition); the director in `advance`, `add_minigames` and `state_finished`; `MiniGame::round_number()` (overridden by the 6 round games); `wrap_minigame_payload<T>` (shared by `send<T>` and the scenarios); and `PartyPrep::send_host_party_settings` made public. **Live:** `PP_SCENARIO=<name>` attaches the scenario to every hosted party; an unknown name exits with the list. `/join` into a scenario party is refused. **Tests:** `tests/scenario-test.cpp` plays each scenario twice. It checks the expected placements, that no input fell due outside PLAYING or was never sent, the same placements and minigame-frame digest on the replay, and no leaked states or tickers. `PP_SCENARIO_PRINT=1` prints paste-ready placements and an input trace. **The 11 scenarios** (4 bots, seed 2026): 6 give their scripted order, Ann, Bob, Cat, Dan, whatever the seed (launch_party, right_on_time, unscrambled, memory_mixer, shell_shuffle, crazy_counting). business_bailout and rps_bracket give the seed's order, recorded. highway_hustle, marble_mania and teambased_pong are `physics`: their recorded placements are checked only on macOS arm64. **Verification:** 52 test cases pass on the plain and ASan/UBSan builds; the 22 scenario runs take 0.66 s, and the physics placements match on both builds. `check:minigames` passes. The TSan + ASan sweep gives TSan 0, ASan 0, UBSan the known 8, 11/11 games and 0 timers after all 44 party ends. Live (`PP_SCENARIO`, a host-only script, 3 backends side by side): launch_party, shell_shuffle and teambased_pong each played twice, the second time with a 3 s host pause. Both plays give the headless placements **and the headless frame digest**. Docker (`docker build backend/`, Alpine gcc, Release): builds with all of `src/dev/` and no compiler warnings. One chaos game against the image (shell_shuffle, 2 loops, a host leave in loop 2) passes with 0 timers left. **Owner decisions (2026-12-12):** (1) inputs read the running game for answers through public accessors: RightOnTime `current_target()`, Unscrambled `correct_guess()`, MemoryMixer `is_target_cell()`, ShellShuffle `get_ball_position_index()`/`cup_count()`, CrazyCounting `target_count()`. That extends `build(builder)` to `build(builder, ctx)`. (2) The phone mirror and `PP_SCENARIO_RECORD` are deferred (follow-ups). **Deviations:** (1) `ScenarioInput::times`, for CrazyCounting's presses up to the target; (2) `round_number()` is the round anchor until Phase 3 (see Recommendation D, "Scenario baseline"); (3) the determinism fixes above, with `ClientIdLess` in its own header because `client.h` would create an include cycle; (4) the frame digest, which hashes only minigame frames (heartbeats and Pause broadcasts follow the wall clock); (5) live mode waits for the host's Start (no auto-start timer); (6) joins into a scenario party are refused; (7) `minigame-idle-test` is kept (idle players are their own path); (8) the director adds a game missing from the settings (unscrambled off localhost). **Found, not fixed:** `Game::add_minigames()` reads `front()` of an empty vector when no minigame is enabled (Start with every game toggled off). **Left for the owner:** watch a few scenarios live on the real host screen. |
| 3a | `RoundMiniGame<Player>` template plus `round`/`max_rounds` wire fields. Convert RightOnTime and Unscrambled | Done (2026-12-12) | 3a, 3b and 3c were planned together (2026-12-12): **`docs/archive/phase-3-plan.md`**. Implementation session 1 = 3a + 3c; session 2 = 3b plus the end-of-phase sweep. Session 1's deviations and results are in that file's "Implementation notes (Session 1)". **Template:** `minigames/round_minigame.h`, `RoundMiniGame<Player>` with `RoundPlayer`. It owns `on_start`/`on_tick`/`process_input` and loops round start → PLAYING → ROUND_RESULT, through the hooks `on_round_start`/`on_round_tick`/`process_round_input`/`on_round_end`/`send_round_result`/`ranks_before`. **Wire:** `MiniGamePayloadType.round`/`max_rounds`, filled by `send<T>` (`MiniGame::max_round_count()`). The frontend builds every input wrapper with `buildMiniGamePayload` (9 PlayerViews and the joystick builder), because flatc's positional TS create breaks with every new wrapper field; the chaos client uses start/add/end. **Games:** RightOnTime and Unscrambled converted, with placements unchanged. Unscrambled's round result now sends the real `submitted` flag. **Tests:** `tests/round-minigame-test.cpp`, plus `Scenario::any_seed` and the "Scenarios under other seeds" test case. Tests pass 61/61 (plain and ASan/UBSan); chaos is clean on TSan and ASan; the Docker image builds and passes a chaos run. Still to do by the owner: phone checks and live `PP_SCENARIO`. |
| 3b | Convert the elimination round games: ShellShuffle, MemoryMixer, TeambasedPong | Done (2026-12-14) | Session 2 of **`docs/archive/phase-3-plan.md`**; its "Implementation notes (Session 2)" list every deviation and the bugs found but not fixed. **What changed:** all three games are `RoundMiniGame` subclasses with `elimination = true` and `end_round_on_timeout = false`. Their sub-phases share the countdown and end the round themselves, through `end_round()`: ShellShuffle's GUESS, MemoryMixer's one-tick HIGHLIGHT, Pong's score or 60 s tie. ShellShuffle's all-guessed goes through the template. Every send goes through `send<T>`; no game builds a `MiniGamePayloadType` by hand any more. The template, the schemas and the frontend didn't change. **Deviations:** (1) the player structs keep their `X_Player` names; (2) the empty `memorymixer_player.cpp` and `teambased_pong_player.cpp` are deleted; (3) Pong's player header no longer includes `client.h` (an include cycle); (4) Pong redraws the teams at a round start if a removal emptied one; (5) each game keeps its own phase-time counter for payload values. **Behaviour changes (planned):** removed players are erased in all three games; MemoryMixer ignores an eliminated player's tap; the round result is sent once (and again on a resume) instead of every tick. **Verification:** the three scenarios give the same input trace and the same placements, Pong's recorded physics included. Tests pass 61/61 on the plain and ASan/UBSan builds. The TSan + ASan sweep is clean (UBSan only the known 8), 11/11 games, 0 timers after all party ends. The ASan host-leave stress (110 leaves) is clean too. The Docker image builds with no gcc warnings and passes chaos for the three games. See "Appendix: Phase 3 results". **Left for the owner:** the live `PP_SCENARIO` runs for the three games, host + 2 phones for one elimination game, and the Session 1 phone checks. |
| 3c | LaunchParty: 2 scored rounds, summed. The practice round is removed | Done (2026-12-12) | Implemented in session 1 of **`docs/archive/phase-3-plan.md`**, together with 3a, on `RoundMiniGame` (`max_rounds = 2`, `end_round_on_timeout = false`). The sub-phases LIGHTS (4 s, public) → WAIT (hidden, 1.5–4 s, drawn at each round start) → GREEN (5 s) share the countdown, and GREEN's expiry ends the round. A round also ends once every player has pressed. The round result lists this round's times; the final result lists the summed `total` (ascending) plus the new `round_times: [long]` in `LaunchPartyResultPayload.fbs`. `pratice` is always false. A resumed phone gets the lights state again. The `launch_party_basic` scenario was rewritten so that only the summed rounds give its order, for any seed. |
| 4 | Compile-time minigame registry, replacing the filesystem scan, the `game.cpp` if-chain, the `game.h` includes and the `disabled` file | Done (2026-12-14) | Planned and implemented in one session; the plan is not a separate doc. **Registry:** `minigames/minigame_registry.h/.cpp` has one designated-initializer line per game (`key`, `min_players`, `max_players`, `local_only`, `create = make<T>`), alphabetical, plus `find_minigame`. It is the only file that includes minigame headers. It replaces: the `std::filesystem` scan (`PartySettings` lists the registry); the `game.cpp` if-chain; the minigame includes in `game.h` and `main.cpp`; `MiniGame::min_players`/`max_players`; and `unscrambled/disabled` (now `local_only = true`). The Docker runtime stage no longer copies `src/minigames`, and neither the server nor `Tests` depends on the working directory any more. **Owner decisions (2026-12-14):** (1) A queued minigame is constructed only when it's played. The queue holds registry entries, and `next_state()` checks `fits()` first, so a skipped game is never built. The scenario director's reseed moved to a new `before_minigame()` hook right before the constructor; `on_queue_fill()` now only pins the settings. (2) Start with no minigame enabled is ignored, and the lobby stays (`PartySettings::AnyMiniGameEnabled`). This fixes 2c's "found, not fixed" crash, which a host could trigger from the settings screen. (3) memory_mixer keeps a minimum of 1 player. (4) **Deviation from Recommendation F:** the server sends the bounds (`FBMiniGameSetting.min_players`/`max_players`, an additive schema change) and `PartySettings.vue` reads them. `minigamePlayerBounds.ts` and the check script's bounds warning are deleted. (5) `MiniGameSettings` is a by-value `{registration, enabled}`, which fixes its leak. (6) The backend skill's wiring steps were corrected now; its full rewrite stays in Phase 5. **Check script:** it parses the registry and reports an error for: a folder without an entry; an unknown or duplicate key; a `make<Class>` not declared in the entry's own folder; and a leftover `disabled` file. All five were checked by breaking the registry, then reverted. **Tests:** new `minigame-registry-test` (4 cases) and a scenario-coverage case (every registered game has a scenario). 66 pass on the plain and ASan/UBSan builds, and also when run from `/`. The `PP_SCENARIO_PRINT` output (placements, input traces and frame digests, for all 11 scenarios and the other seeds) is identical to before, apart from the unseeded party ids. **Verification:** see "Appendix: Phase 4 results". **Deviation:** `leaderboard.cpp` now includes `<cmath>`. It got it through the minigame headers in `game.h`; gcc (the Docker image) caught it, macOS libc++ didn't. **Visible change:** the host's settings list is alphabetical; it used to be in filesystem order. **Left for the owner:** on the host page, check that the settings list includes unscrambled on localhost; that with 1 player highway_hustle shows the orange border and "2 - 12" while memory_mixer shows no warning; that Start with every game off stays in the lobby; and that a 2-game party plays both games. **Found, not fixed:** the frontend doesn't disable Start when no game is enabled. The backend ignores it, but the host gets no feedback (a frontend-plan follow-up). |
| 5 | Rewrite the `create-minigame-backend` skill and the backend sections of `CLAUDE.md` | Done (2026-12-14) | Planned and implemented in one session. **Owner decisions (2026-12-14):** (1) `CLAUDE.md` gets an audit, not a restructure: its rules also apply when editing existing games, so they stay; (2) two small guardrails, so forgetting a step fails loudly (a deviation from docs-only, owner-approved); (3) the skill is verified by a dry run. **Skill:** `.claude/skills/create-minigame-backend/SKILL.md` is rewritten (no banner). It covers: a definition of done (game folder, registry line, scenario, test row, chaos bot); a design interview (rounds, sub-phases, secret lengths *and* secret values, tick, bounds, `local_only`); a base-class decision table (`RoundMiniGame` for anything with rounds: fixed, elimination, an elimination cap, sub-phases with `end_round_on_timeout = false`); a reference game per shape; `MiniGame` and `RoundMiniGame` skeletons; the sub-phase pattern; the countdown/`send<T>`/`pp::`/`clock_ms`/`ClientIdLess` rules; the registry; writing and recording a scenario (round anchoring, `.times` returning 0, a grid of tries for a window that moves with the seed); tests; the chaos bot; a checklist; pitfalls. `create-minigame-schemas`: the wrapper's `round`/`max_rounds` (no round field in new payloads), `schemes/shared/` and `Message.timer`, the secrecy rule for `time_left` and drawn values, empty input tables, `include` for an enum two payload files share. **Guardrails:** (a) the per-game cases in `minigame-idle-test.cpp` and `player-removed-test.cpp` are one table, `tests/minigame-test-cases.h` (expected screens, hidden flag, player count), looped with a `SUBCASE` per game. A new coverage case fails for a registered game without a row (checked by deleting a row). RPS's bye and 2-player cases stay separate. 66 → 49 test cases, same coverage. The scenario-coverage message printed the key as a pointer; it's fixed. (b) `sanitizer-run.sh` takes its default game list from `minigame_registry.cpp` (bash 3.2-safe; an explicit game argument still overrides). **`CLAUDE.md`:** every path and backend claim was checked against the code. Fixed: "Adding a new minigame" (registry, scenario, test row, chaos bot; `check:minigames` needs the frontend views), the `.fbs` count, the idle/removed test line, and the sanitizer runner's game list. **Dry run:** a fresh agent, given only the two skills in a throwaway worktree, built a new elimination game (Tap or Trap: a hidden random wait, then TAP/TRAP) end to end. Schemas, class, registry, an `any_seed` scenario, test row and chaos bot: Tests 49/49 (plain and ASan/UBSan), its scenario passing under 6 seeds, chaos reaching the podium. No error got through that the skills should have caught. Its gaps were fixed in the skills: the elimination cap; false starts in early sub-phases; everyone out in one round; secret values; scenario timing; the shared-enum `include`; `local_only` removal; the logo. The worktree was discarded. **Verification:** `Tests` 49/49 on the plain and ASan/UBSan builds, with no sanitizer reports; the chaos sweep (plain build, list from the registry) 11/11; `check:minigames` passes. **Not in scope:** the frontend skill. |

---

## Context

The backend has grown one minigame at a time. Each of the 11 minigames copies the same lifecycle
boilerplate: 2–4 `ThreadTimer`s, an introduction countdown, pause/resume, a result timeout and a
hand-written ranking loop. Round-based games each reimplement their own round loop. The owner
asked for four things:

1. **A round template.** A minigame declares its max rounds and its player data model, and shared
   code handles the rest.
2. **A timer rework.** Remove the 3-timers-per-minigame pattern. Make everything one interval and
   send a time-left value in every state. The frontend doesn't have to use it yet.
3. **A thread-safety investigation.** There is an occasional "mutex error". Can two players'
   messages collide? Would a queue help?
4. **LaunchParty as a 2-round game** in the new round system, instead of practice plus real.

Plus: report other infrastructure findings so the owner can choose which to add.

Method: I read every backend source file in full (about 10k lines), checked the uWebSockets /
uSockets source in the Conan cache, and checked the flatc-generated header. Every claim below
cites the file it comes from.

### Decisions made with the owner (2026-12-02)

- **Tick model:** each state declares a fixed tick once, in its constructor. **Default 100 ms.**
  It can't change at runtime. Physics games declare their own rate.
- **LaunchParty scoring:** 2 rounds, **sum of both reaction times**. Lowest total wins. Today's
  false-start and no-press penalties apply in each round.
- **Extra findings:** only the **compile-time minigame registry** becomes a phase (Phase 4). The
  other findings are recorded under "Findings not taken up" so they aren't lost.
- **Testing:** the owner proposed scripted, repeatable minigame playthroughs that run entirely
  **inside the backend**: the seed, scripted bot players and their timed inputs are all
  server-side, and the frontend just watches. There are no network dependencies, so it's fully
  deterministic. Adopted as Phase 2c. A small external chaos client (Phase 0) remains only for
  the race/crash checks, which need real sockets.

---

## Headline recommendation

**Run all game logic on the uWebSockets event-loop thread, and delete the thread-per-timer
`ThreadTimer`.** One uSockets timer on that loop drives every party. Each game state gets one
fixed tick and one `Countdown`, which feeds a time-left value stamped into every outgoing message.
On top of that single-threaded core, add a `MiniGame` lifecycle base class, which removes the
copied intro/pause/result boilerplate. Then add a `RoundMiniGame<Player>` template that six games
share, LaunchParty included.

The answer to the direct question: **two players sending at the same moment cannot collide.**
uWS runs one event loop on one thread (`uWS::SSLApp()…run()`, `backend/src/websocket.cpp:139`), so
incoming messages are already processed strictly one after another. The owner's instinct that a
queue fixes this is right, and **the event loop already is that queue.** The real problem is that
game updates don't go through it. Every `ThreadTimer` runs its callbacks on its own detached
thread, at the same time as the loop thread. That is also the most likely source of the mutex
error (Finding 1).

---

## Finding 1: how threads actually work today, and where they collide

**Threads in a running party:**
- **The uWS loop thread** runs all socket callbacks (upgrade/open/message/close), so every
  `process_input`, join, leave, resume and sweep happens here.
- **Two global `ThreadTimer`s** live in `websocket.h`: the heartbeat and the sweep trigger.
- **Every timed state's timers.** `ThreadTimer::setInterval`/`setTimeout`
  (`util/thread_timer.h:105-124`) spawn a new detached `std::thread` on every call. There are 33
  `ThreadTimer` members in `backend/src`: 29 declared by minigames, the inherited
  `MiniGame::timer`, the Leaderboard's, and the 2 global ones. There are 39 `set*` call sites. A
  running minigame has 2–4 live timer threads.

**Shared data touched from more than one thread without any lock:**

1. **Every send iterates global maps off-thread.** `Party::send_message` calls `get_clients()`,
   which calls `client_repository.Find(...)` and iterates the global `std::map<int, Client>`
   (`party.cpp:35-39,53-72`). It does this on the timer thread, while the loop thread
   inserts/erases clients on join, resume and sweep. Iterator invalidation can crash it. This
   happens on every tick of every running game.
2. **The heartbeat** (`websocket.cpp:9-15`) iterates `party_repository` and every client on its
   timer thread every 5 s. That interval was 45 s before the reconnect work, so this race now
   happens 9× more often.
3. **Minigame state.** `process_input` (loop thread) runs against `update()` (timer thread). The
   worst cases insert into a `std::map` that the other thread is iterating: `players[from]` in
   `launch_party_mini_game.cpp:147`, `unscrambled_mini_game.cpp:207`,
   `business_bailout_minigame.cpp:226`, `crazycounting_mini_game.cpp:166` and
   `memorymixer_mini_game.cpp:461`. These insert the host, or a late joiner, on first input.
4. **`Game::current_gamestate`** is reassigned on a timer thread. `finished()` calls
   `nextGameState`, which creates the new state and calls `start()`, while the loop thread is
   dispatching `process_input` to the same pointer.
5. **Leaderboard.** `vote_skipped_players.push_back` on the loop thread
   (`leaderboard.cpp:51`) races the timer thread iterating it (`:119`). A vector reallocation can
   crash it. A host skip on the loop thread can also coincide with the timer's own `finished()`,
   which would start two next states. The window for that is tiny.
6. **`client_repository[id]`** is an `operator[]` that **inserts** a default `Client`. It's
   called from timer threads in MemoryMixer and CrazyCounting (11 sites). If a player was
   removed, it inserts into the global map off-thread.
7. **`ThreadTimer`'s own internals** (`util/thread_timer.h`):
   - `active`/`paused` are plain `bool`s that one thread writes and another reads (UB).
   - **Zombie threads, which is the bug the owner described.** `clear()` sets `active = false`
     and notifies. If the same timer is `set*` again right away, `active` flips back to `true`
     before the old thread re-checks its `while (active)`. The old thread then keeps looping with
     its *old* handler, and keeps decrementing the shared `timeout_time_left`. The result: "the
     timeout's function also fires on every interval".
   - `pause(int)` (`:40-45`) **sleeps on the calling thread**. MemoryMixer calls it from its own
     timer callback (`memorymixer_mini_game.cpp:242`), which blocks that thread for 5 s. It also
     resets `paused = false` afterwards, which silently cancels a host pause issued during those
     5 s.
   - `setTimeout` polls in 100 ms steps and fires one step after reaching 0, so it's always about
     100 ms late. Intervals drift, because `wait_for` restarts after each handler, and a spurious
     wakeup skips a tick.
8. `std::rand()` is called from many threads. It isn't thread-safe. That's mostly harmless here.

**The mutex error, most likely cause.** The message "mutex lock failed: Invalid argument" is the
`std::system_error` that libc++ throws when it locks a *destroyed* `std::mutex`: macOS pthread
returns `EINVAL` for one. The sequence:
- The timer threads are detached.
- `~ThreadTimer` calls `clear()`, which notifies the condition variable, and then immediately
  destroys `m` and `cv`.
- The worker thread was just woken by `notify_all` and is about to re-lock `m`.

This happens whenever a timed state is destroyed while its timer threads are alive. In practice
that means a party ending during a minigame or leaderboard: since the reconnect work, a host
refresh or tab close ends the party right away; the host grace period expiring does too. That
calls `~Game`, which deletes the current state and its timers. The window is narrow, which fits
"almost never". If the delete lands while `update()` is mid-run, that's a use-after-free as well.
On Linux (production) glibc doesn't validate a destroyed mutex, so the same race is silent UB:
random segfaults or corrupted state instead of a clear error.
**Confirm this in Phase 0** with an ASan run of the chaos client's host-leave-mid-minigame loop.

## Finding 2: every finished game state is leaked, and today that leak holds things up

`Game::nextGameState` and `handle_new_minigame` overwrite `current_gamestate` without deleting
the old state (`game.h:49`, `game.cpp:183,224,236`). Every finished PartyPrep, MiniGame and
Leaderboard is leaked for the life of the party. That includes MarbleMania's Box2D world and the
other maps. But it's load-bearing: `finished()` runs *inside the finished state's own timer
callback*, so deleting it there would be a use-after-free. The new core has to make transitions
happen at a safe point (Phase 2a) before states can be freed.

## Finding 3: duplication catalogue (what the base classes absorb)

| Pattern | Copies | Where it goes |
|---|---|---|
| Intro: a 500 ms `setInterval`, decrement, send intro, at 0 clear the timer and start | 11 (identical apart from bugs, e.g. `teambased_pong_minigame.cpp:41-46` sends the intro again after starting) | `MiniGame` base (2b) |
| `pause()`/`resume()` forwarding to every timer | 11 (+ Leaderboard) | `Game` stops ticking while paused (2a/2b) |
| A destructor that clears every timer | 11 (RPS forgets `introduction_timer`, `rps_bracket_minigame.cpp:14-17`) | gone with `ThreadTimer` (2b) |
| `start_result()`: send results, then `setTimeout(finished, N)` | 11 | the base's `RESULT` stage plus `result_duration` (2b) |
| A second "delay before results" timer (HH 1 s, MM 2 s) | 2 | `end_game(linger)` (2b) |
| A host lookup loop over `get_clients()` | 4 (plus `game->party->host` used elsewhere) | `host()` helper (2b) |
| `builder.CreateString(get_camel_case_name())` + `CreateMiniGamePayloadType` + filter + `send_gamestate` | 38 / ~40 sites | `send<T>()` helper (2b/3) |
| Sort with tie-sharing placements in `getMinigameResult` | 9 | `rank_by()` (2b) |
| "All players submitted → end the phase early" | 5 | `RoundMiniGame` (3a) |
| A hand-rolled round loop (round counter, round-result wait, next round) | 6 | `RoundMiniGame` (3a–3c) |

**Real bugs inside the duplicated code.** The shared helpers fix all of these in one go:
- **Invalid comparators (UB in `std::sort`, can crash).** These return `true` for equal elements:
  `launch_party_mini_game.cpp:234-239`, `right_on_time_mini_game.cpp:307-312`,
  `unscrambled_mini_game.cpp:319-327` and `crazycounting_player.cpp:50`.
  `memorymixer_player.cpp:26` returns `rand() % 2`.
- **Out-of-bounds read.** `crazycounting_mini_game.cpp:244` reads `sorted_players[i + 1]` on the
  last element.
- **Wrong union tag.** `crazycounting_mini_game.cpp:155-156` tags a `PlayerUpdate` payload as
  `GameStatePayload_CrazyCountingPlayerInputPayload`. The frontend only survives because
  `readPayload` ignores the tag.
- **`RightOnTime::resume()` (`right_on_time_mini_game.cpp:49-57`)** sends the *final* results to
  everyone whenever it resumes mid-round.

## Finding 4: the round games, as they are today

| Game | Rounds | Ends when | Phases inside a round | Round result | Player data |
|---|---|---|---|---|---|
| RightOnTime | fixed 3 | round 3 done | play (ends at target+10 s or when all submitted) | 5 s, host only | `round_1..3_diff`, `round_1..3_submitted`, `total_diff`. Hard-coded per round, with a `Target` struct of round_1..3 fields |
| Unscrambled | fixed 4 | round 4 done | play 20 s or all submitted | 5 s | score, guess, time_taken, temp_time_taken |
| MemoryMixer | unlimited | ≤ 1 active | memorise 15 s → guess 10 s → highlight tick | 5 s (blocking sleep!) | submitted x/y, finished_round, eliminated |
| ShellShuffle | unlimited | ≤ 1 active | reveal → shuffle (no timer) → guess | 4 s | guessed_cup, was_correct, eliminated, finished_round |
| TeambasedPong | unlimited | ≤ 1 active | team prep 5 s → play ≤ 60 s (ends on a score) | 3 s | team, played_matches, joystick_y |
| LaunchParty | practice + 1 | after the real round | lights 4 s → wait for green (random 1.5–4 s) → green 5 s | 5 s (practice), 10 s final | reaction_time, lag_time |

RPSBracket runs concurrent bracket matches. It's not a round loop, so it stays on the plain
`MiniGame` lifecycle.

---

## Recommendation A — single-threaded game loop (Phase 1)

**Goal:** remove every data race and the mutex crash with the smallest possible diff, before any
refactor.

- **`GameLoop`**, a new file `backend/src/util/game_loop.h/.cpp`. **One** uSockets timer on the uWS
  loop for the life of the process:
  - Create it with `us_create_timer((us_loop_t*) uWS::Loop::get(), 0, 0)` +
    `us_timer_set(t, cb, LOOP_RESOLUTION, LOOP_RESOLUTION)`, in `WebSocket::init()` after the
    `App` is constructed and before `.run()`. Both functions are in `libusockets.h`, which ships
    with the Conan uWS 20.71.0 package.
  - Make `LOOP_RESOLUTION` 5 ms.
  - Record the loop's `std::thread::id` at startup. uWS runs on the main thread, and the
    `WebSocket` constructor already registers timers before `init()`.
  - **Why one never-closed timer, and not one per timer or per game:** on macOS, uSockets' kqueue
    backend frees a closed timer immediately, *without* removing it from the batch of events
    currently being dispatched. See `us_timer_close` in `eventing/epoll_kqueue.c`; the epoll path
    goes through `us_poll_stop`, which does clear it. Closing timers while the loop is running is
    therefore a use-after-free hazard on the dev machine.
- **`ThreadTimer`, re-implemented without threads.** It keeps the same public API, so minigames
  don't change:
  - Each `set*` registers `{callback, interval, next_due (steady_clock), repeat}` under a **fresh
    registration id** in a global registry. `clear()` and the destructor unregister it. That
    makes the zombie bug structurally impossible.
  - `pause()` stores the remaining time; `resume()` re-arms the timer.
  - On each wake, `GameLoop` snapshots the due ids. For each one, it re-looks the id up (a
    callback may have destroyed other timers), unregisters it first if it's one-shot, and then
    calls it.
  - Cap catch-up at a few firings per wake.
  - Timeouts become exact. Intervals stop drifting.
- **Delete `pause(int)`.** MemoryMixer's round-result sleep becomes a non-blocking extra phase in
  its `update()`: count `round_results_time` down, then run the code that used to follow the
  sleep. Phase 3b replaces this again.
- **Heartbeat and sweep** stay `ThreadTimer`s, but they now fire on the loop. The sweep no longer
  needs `server_loop->defer`.
- **`Party::send_message` sends directly** (`client->send`) instead of one `defer` per client. The
  defer only existed for cross-thread calls, and sending directly also restores program order.
- **`assert_loop_thread()`**, a debug check, goes in `Party::send_message`, `Game::process_input`,
  `ClientRepository::CreateClient/RemoveClient` and `ThreadTimer::set*`. It catches any future
  code that reintroduces a thread.
- **Rule, enforced by comment and assert:** a party is never ended from inside a timer callback
  or a tick. That only happens from socket handlers or the sweep.
- **Instrumentation:** `GameLoop` measures each wake and logs a warning when one takes more than
  10 ms, along with the party count. This gives real numbers for the single-thread budget below.
- The finished-state leak stays as it is in this phase. Phase 2a fixes it.

**Performance budget.** All parties now share one core. Every tick is small: ≤ 16 players, Box2D
worlds of a few dozen bodies, payloads of 100–800 bytes. Rough estimate: tens of concurrent
parties fit comfortably, even in today's Debug build. If the wake-duration log ever shows
saturation, the first lever was a Release build (done after Phase 1, see "Findings not taken up"). The second is
uWS's documented multi-loop model: one `App` per thread, with parties pinned to a loop. That's
out of scope.

**Done when:**
- a TSan run of the chaos client reports no races in our code (compare with the Phase 0
  baseline);
- the chaos client's host-leave-mid-minigame loop survives 50+ runs under ASan;
- all minigames still play through in the chaos client;
- the `CLAUDE.md` "Threading" bullets and gotcha are corrected: callbacks run on the loop, and
  there is no defer.

## Recommendation B — tick and countdown core (Phase 2a)

**Ticks.** `GameLoop` calls `game->advance(elapsed_ms)` for every party on each wake. Keep Phase
1's idle cadence: the loop wakes every `LOOP_RESOLUTION` only while something is ticking and every
`IDLE_RESOLUTION` (1 s) otherwise, because the server runs on a Raspberry Pi. So `GameLoop::resolution()`
must also return `LOOP_RESOLUTION` while any party's current state has `tick_interval > 0` and isn't
paused, and a state becoming current or being resumed must re-arm the loop at once. `Game`
runs a **fixed-step accumulator** for its current state:

```cpp
void Game::advance(int elapsed) {
    apply_pending_transition();
    GameState* s = current_gamestate;
    if (!s || s->paused || s->tick_interval <= 0) { accumulator = 0; return; }
    accumulator += elapsed;
    for (int steps = 0; accumulator >= s->tick_interval && steps < MAX_CATCHUP_STEPS; steps++) {
        s->countdown.tick(s->tick_interval);   // time-left is always exact, for every state
        s->tick(s->tick_interval);
        accumulator -= s->tick_interval;
        if (pending_state) { apply_pending_transition(); break; }
    }
}
```

- `tick_interval` is fixed in the state's constructor. The **default is 100 ms**
  (`DEFAULT_TICK_INTERVAL`). States with no timer at all (PartyPrep) use 0, which means "not
  ticked". In 2a, legacy minigames also use 0, because they still drive themselves with
  `ThreadTimer` until 2b.
- Pause = `Game` stops ticking. Countdowns freeze on their own, and the accumulator resets, so the
  paused time never "catches up".
- `GameState` gets `tick(int dt)` (default no-op) and `start()` (called when the state becomes
  current). `update()` stays the minigames' pure virtual until 2b removes it.

**`Countdown`** (new file `backend/src/util/countdown.h`). This is the one time source a state
exposes:

```cpp
class Countdown {
public:
    void start(int duration_ms);        // public: reported to clients
    void start_hidden(int duration_ms); // expires normally, but reports -1 (the duration is a secret)
    void stop();                        // no timer: reports -1, never expires
    void tick(int dt);
    bool expired() const;
    int remaining() const;              // internal, for game logic
    int public_time_left() const;       // -1 when stopped or hidden
    int public_duration() const;
};
```

**The time-left is public information.** Every phase whose length encodes the answer must use
`start_hidden()`:
- RightOnTime's play phase ends at target + 10 s;
- LaunchParty's wait-for-green is random;
- BusinessBailout's random 15–50 s run is the crash point itself.

Broadcasting any of these would give the game away.

**Protocol: the time-left goes in every message.**
- Add a new file `schemes/shared/StateTimer.fbs`:
  `table FBStateTimer { time_left: int = -1; duration: int = -1; }` (ms; -1 = no timer).
  - It can't live in `payloadtypes/` (every file there becomes a `MessageType`) or in
    `minigamedata/` (every file there becomes a `GameStateType`).
  - `builder.sh` gets an include loop for `schemes/shared/*.fbs`.
- The root `table Message` that `builder.sh` emits gets a `timer: FBStateTimer;` field.
- `Party::send_gamestate`, `send_party_prep` and `send_leaderboard` stamp it from
  `game->current_state()->countdown`, and leave it out when `public_time_left() < 0`.
  - That means **zero changes at the ~40 send call sites**, and a time-left on minigame,
    leaderboard and (where timed) every other screen.
  - `FlatbufferMessageBuilder` messages (Host, Join, Resume, Connection, Pause) carry no timer.
- This is an additive schema change. The frontend only regenerates, and `type-check` must stay
  green. Reading `message.timer()` in the frontend is a separate, later piece of work.

**State transitions without leaks.**
- `GameState::finished()` calls `game->state_finished(this)`. `Game` works out the next state with
  today's rules (PartyPrep → first minigame; MiniGame → `update_leaderboard` + Leaderboard;
  Leaderboard → next minigame or PartyPrep) and stores it in `pending_state`. It does **not**
  switch yet.
- `apply_pending_transition()` deletes the old state, installs the new one, resets the
  accumulator and calls `start()`. It runs only at safe points: the start of `advance`, after each
  tick, and after each `process_input`, `clients_changed`, `client_resumed` and
  `host_disconnected` dispatch. That's never on the finished state's own call stack.
- A repeated or late `finished()` is ignored (pending already set, or the caller isn't current).
- This replaces the `nextGameState<T>` `typeid` template and fixes Finding 2.
- In 2a, legacy minigames call `finished()` from a `ThreadTimer` callback. It's applied in the same
  `GameLoop` wake, after the timer walk.
- `~Game` deletes current, pending and the queue.

**Migrated in 2a:**
- **Leaderboard:** `tick_interval = 1 SECONDS`, `countdown.start(10 s / 120 s podium)`. Its
  `ThreadTimer` and `pause()`/`resume()` go away.
- **PartyPrep:** `tick_interval = 0`. `update(0)` becomes a private `send_lobby_state()`. The
  constructor's send moves into `start()`.
- The duplicated pause broadcast becomes one `GameState::set_paused` base implementation.
- `Game::current_state()` accessor.

**Ask the owner in 2a:** `handle_new_minigame` runs `party->settings->number_of_rounds++` whenever
it skips a minigame that doesn't fit the player count (`game.cpp:218`). That looks like a bug: it
makes one extra game get played per skip, and the host's displayed round setting creeps up across
games. Confirm before changing it.

**Testability, new with this design.** Logic is single-threaded, time is injected through
`advance()`, sends are direct, and `Client::send` is a no-op when `ws == nullptr`. Together that
means doctest tests can build a `Party` with socket-less clients and run whole state flows
deterministically. Use this from 2a onwards. The first test: leaderboard countdown → transition →
the old state is deleted.

## Recommendation C — `MiniGame` lifecycle base (Phase 2b)

`MiniGame` becomes a template-method state machine. Minigames only implement the gameplay hooks:

```cpp
enum class MiniGameStage : uint8_t { INTRODUCTION, PLAYING, ENDING, RESULT };

class MiniGame : public GameState {
public:
    explicit MiniGame(Game* game, int tick_interval = DEFAULT_TICK_INTERVAL);
    void start() final;                  // INTRODUCTION: countdown.start(introduction_duration), send intro
    void tick(int dt) final;             // stage machine below
    virtual std::vector<std::pair<Client*, int>> getMinigameResult() = 0;
    // get_display_name / get_camel_case_name / get_description unchanged
protected:
    int introduction_duration = 7 SECONDS;   // per-game config, set in the constructor
    int result_duration = 5 SECONDS;
    virtual void on_start() = 0;             // was start_minigame()
    virtual void on_tick(int dt) = 0;        // was update(), only while PLAYING
    virtual void send_results() = 0;         // was start_result() minus its setTimeout
    virtual void process_input(const MiniGamePayloadType* payload, Client* from) = 0;
    virtual void on_resumed() {}             // e.g. MarbleMania resends obstacles
    void end_game(int linger = 0);           // PLAYING → ENDING (linger ms) → RESULT
    Client* host() const;                    // game->party->host
    std::vector<Client*> players() const;    // current non-host clients
    MiniGameStage stage() const;
    template <typename T> void send(const std::function<bool(Client*)>& filter,
                                    flatbuffers::FlatBufferBuilder& b, flatbuffers::Offset<T> payload);
};
```

**The stages:**
- **INTRODUCTION:** sends the intro payload at start and then every 500 ms of countdown, whatever
  the tick rate. When it expires: PLAYING, `countdown.stop()`, `on_start()`.
- **PLAYING:** calls `on_tick(dt)`.
- **ENDING:** waits out the linger.
- **RESULT:** `countdown.start(result_duration)` and `send_results()`. When it expires:
  `finished()`.
- `end_game()` is allowed from `on_start` (RPS with fewer than 2 players), from `on_tick`, and
  from `process_input`.
- `client_resumed` default: in INTRODUCTION, resend the intro; in RESULT, resend `send_results()`.

**`send<T>()` removes the union-tag bug class:**
- `GameStatePayload tag = GameStatePayloadTraits<T>::enum_value`. flatc already generates these
  traits in `messageClass_generated.h`.
- `GameStateType type = static_cast<GameStateType>(tag - 1)`. `builder.sh` emits both enums from
  the same array; the union only adds `NONE = 0` in front.
- A doctest walks every union value and asserts
  `EnumNameGameStateType(v - 1) + "Payload" == EnumNameGameStatePayload(v)`, so the invariant is
  guarded.
- The helper also creates the camel-case name string and the wrapper.
- 2b converts CrazyCounting (fixing its wrong tag) and the 5 non-round games. Round games adopt
  it when Phase 3 rewrites them.

**`rank_by()`** (new file `backend/src/util/ranking.h`) is standard competition ranking ("1224"):

```cpp
// Sorted best-first by `better` (must be a strict weak ordering, never true for equal items);
// items equivalent under `better` share a placement.
template <typename T, typename ClientOf, typename Better>
std::vector<std::pair<Client*, int>> rank_by(std::vector<T> items, ClientOf client_of, Better better);
```

It uses `std::stable_sort` and replaces every hand-written ranking except MarbleMania's
(`map->GetFinalPlacements()`) and RPS's bracket placement. Comparators (keep each game's tie
meaning):

| Game | Comparator |
|---|---|
| LaunchParty | reaction_time ascending (3c changes this to the summed total) |
| RightOnTime | total_diff ascending |
| Unscrambled | score descending, then time_taken ascending |
| BusinessBailout | bail value descending |
| CrazyCounting | \|count − target\| ascending, then submitted first, then last_changed ascending |
| MemoryMixer | finished_round descending |
| ShellShuffle | survivor (finished_round −1) first, then finished_round descending |
| TeambasedPong | played_matches descending |

This fixes the invalid comparators and the out-of-bounds read from Finding 3.

**Migration recipe, applied mechanically to all 11 minigames:**
1. Delete the `introduction_timer`/`minigame_timer`/`result_timer`/`results_timer` members,
   `start_introduction`, `introduction_update`, the destructor's timer clears, and
   `pause`/`resume`. Move any extra work into `on_resumed()`.
2. `start_minigame()` becomes `on_start()`, without its `setInterval`. Declare the tick in the
   constructor: `: MiniGame(game, 33)`.
3. `update(dt)` becomes `on_tick(dt)`. `minigame_timer.clear(); start_result();` becomes
   `end_game();`. HH's and MM's delayed `timer.setTimeout(start_result, …)` becomes
   `end_game(1 SECONDS)` and `end_game(2 SECONDS)`.
4. `start_result()` becomes `send_results()`. Set `result_duration` in the constructor.
5. `getMinigameResult()` becomes `rank_by(...)`, except MarbleMania and RPS.
6. Host lookup loops become `host()`. `client_repository[...]` becomes `player.client->name`, or a
   non-inserting `Get`.
7. **Round games are migrated mechanically only.** Their round logic stays inside `on_tick`
   for now; Phase 3 restructures it. Remove RightOnTime's broken `resume()` resend.
8. Set the `countdown` wherever there's a meaningful public timer (see the table).
9. Replace every `std::rand()`, `std::random_device` and `time(nullptr)` seed in the minigame,
   map, entity and `Game` code with `pp::rng()`. Route every wall-clock read in game logic through
   `game->clock_ms()`. See "Prerequisites for determinism"; Phase 2c's scenarios depend on both.
10. When all 11 are done, move the heartbeat (5 s) and the sweep (1 s) into `GameLoop` as built-in
   periodic tasks (**already done in Phase 1**: `GameLoop::every`, and `WebSocket` has no timer
   members any more). Then delete `util/thread_timer.h` and `GameState::update`.

| Game | Tick today → declared | result_duration | End | Countdown (public time-left) | Notes |
|---|---|---|---|---|---|
| business_bailout | 100 → 100 | 10 s | `end_game()` at minigame_time | **hidden** | path index = time/dt: the tick must stay 100 |
| crazy_counting | 32 → 32 | 5 s | 30 s or all submitted | public 30 s | fix the union tag with `send<T>`; keep player updates at 1/s |
| highway_hustle | 33 → 33 | 5 s | `end_game(1 SECONDS)` when nobody is alive | none | |
| marble_mania | 50 → 50 | 5 s | `end_game(2 SECONDS)` on FINISHED | placement 15 s public, then none | `sended_obstacles = false` moves to `on_resumed()`; the frontend's `NETWORK_TICK_MS = 50` must stay matched |
| rps_bracket | 500 → 500 | 5 s | when the final has a winner; `end_game()` in `on_start` if < 2 players | none (per-match timers are in its payload) | `getMinigameResult` pops a stack (destructive): call it once |
| launch_party | 100 → 100 | 10 s | after its round (rewritten in 3c) | lights public, wait-for-green **hidden** | |
| right_on_time | 100 → 100 | 5 s | after round 3 | play **hidden**, round result public | delete the `resume()` resend bug |
| unscrambled | 100 → 100 | 5 s | after round 4 | public 20 s / 5 s | has a `disabled` file (local only) |
| memory_mixer | 300 → 300 | 5 s | ≤ 1 active | public memorise/guess/round result | |
| shell_shuffle | 50 → 50 | 6 s | ≤ 1 active | public reveal/guess, none while shuffling | |
| teambased_pong | 33 → 33 | 6 s | ≤ 1 active | public prep/play/round result | frontend `NETWORK_TICK_MS = 50` vs backend 33 ms: a frontend follow-up, don't change the backend |

Every game keeps **today's effective rate**, so 2b changes no behaviour. The 100 ms default is
for new minigames and for any game that doesn't declare a rate. After 2b, `ThreadTimer` and all 33
timer members are gone. A minigame has no timer object at all.

## Recommendation D — the round template (Phases 3a/3b)

New file `backend/src/minigames/round_minigame.h`, header-only because it's a template:

```cpp
struct RoundPlayer {
    Client* client = nullptr;
    bool submitted = false;          // reset at every round start
    bool eliminated = false;
    int eliminated_in_round = 0;     // 0 = never
};
enum class RoundStage : uint8_t { PLAYING, ROUND_RESULT };

template <typename Player>           // the minigame's data model: struct X : RoundPlayer { ... }
class RoundMiniGame : public MiniGame {
    static_assert(std::is_base_of_v<RoundPlayer, Player>);
protected:
    // config, set in the constructor
    int max_rounds = 0;                        // 0 = no fixed count (elimination decides)
    int round_result_duration = 5 SECONDS;
    bool elimination = false;                  // also ends when active players <= 1
    bool end_round_when_all_submitted = true;
    bool end_round_on_timeout = true;          // false for games whose sub-phases manage expiry

    std::map<int, Player> players;             // client_id → player, every non-host client at on_start
    int current_round = 0;
    RoundStage round_stage = RoundStage::PLAYING;

    // hooks
    virtual void on_round_start(int round) = 0;   // reset per-round data; countdown.start/start_hidden/stop
    virtual void on_round_tick(int dt) {}          // gameplay + sends; game-specific sub-phases live here
    virtual void on_round_end(int round) = 0;      // scoring; call eliminate()
    virtual void send_round_result() = 0;
    virtual bool ranks_before(const Player& a, const Player& b) const = 0;

    // helpers
    void end_round();                       // PLAYING → ROUND_RESULT, idempotent
    Player* find_player(const Client*);     // never inserts: nullptr for host / late joiner / removed
    void submit(Player&);
    void eliminate(int client_id);
    int active_player_count() const;
    bool all_active_submitted() const;
    bool is_last_round() const;             // (max_rounds && round >= max_rounds) || (elimination && active <= 1)

    // implemented by the template
    void on_start() final;                  // register players, start round 1
    void on_tick(int dt) final;
    std::vector<std::pair<Client*, int>> getMinigameResult() final;   // rank_by(players, ranks_before)
    void clients_changed(int client_id, bool joined) override;        // a removed player leaves `players`
};
```

**The flow:**
- **Round start:** `++current_round`, reset `submitted` for active players, set PLAYING, call
  `on_round_start`.
- **Each tick in PLAYING:** call `on_round_tick`. Then, if all active players submitted (and that
  option is on), or the countdown expired (and that option is on), call `end_round()`.
- **`end_round()`:** call `on_round_end`, switch to ROUND_RESULT, start
  `round_result_duration`, call `send_round_result`.
- **Each tick in ROUND_RESULT:** when the countdown expires, `is_last_round()` decides between
  `end_game()` and the next round start.
- Every game shows the last round's result before the final results, as they all do today.
  `client_resumed` resends the round result while in ROUND_RESULT.
- `clients_changed` erasing removed players keeps `active_player_count()` and
  `all_active_submitted()` right. Memory safety no longer depends on it: since the 2b follow-up, a
  removed `Client` stays allocated until its party ends.

**Scenario baseline (from 2c).** Each converted game's scenario (`backend/src/dev/scenarios/`) must
keep its placements; LaunchParty's is rewritten in 3c.
- `RoundMiniGame` overrides `MiniGame::round_number()` as `current_round`. It must keep 2c's
  meaning: the round number changes on the tick `on_round_start` runs, which is the first sub-phase
  of the round, not the end of the previous round's result. Scenario inputs are timed from that tick.
- Keep the public answer accessors the scenarios read, re-pointed at the new members:
  - RightOnTime: `current_target()`;
  - Unscrambled: `correct_guess()`;
  - MemoryMixer: `is_target_cell(x, y)`;
  - ShellShuffle: `get_ball_position_index()` and `cup_count()`.
- Run `./build/Tests -tc=Scenarios` after each conversion. If a scenario fails, the conversion changed
  behaviour.

**Wire fields.** `builder.sh` adds `round: short; max_rounds: short;` to the generated
`MiniGamePayloadType`. `send<T>` fills them through a virtual `round_info()`: 0/0 for non-round
games, `max_rounds = 0` for elimination games. Additive, so the frontend only regenerates.
*Correction (2026-12-12, Phase 3 planning):* not for TypeScript. flatc's TS
`createMiniGamePayloadType(...)` takes every field positionally, so 11 frontend call sites and the
chaos client would stop compiling. The fields stay on the wrapper; the frontend builds wrappers
through a new `buildMiniGamePayload` helper (start/add/end, tag derived from the type). The accessor
is `MiniGame::max_round_count()` beside `round_number()`, not `round_info()`. See
`docs/archive/phase-3-plan.md`.

**3a, the fixed-round reference conversions:**
- **RightOnTime:**
  - `max_rounds = 3`.
  - `struct Player : RoundPlayer { std::array<int, 3> diffs; int total_diff; }`. The per-round
    targets become a `std::vector<Target>`, which replaces the `round_1..3_*` fields and the
    triple-branched `update()`.
  - `on_round_start`: `countdown.start_hidden(target + 10 s)`. A local `elapsed` drives the
    payload's `time`.
  - `on_round_end`: a player who didn't submit gets diff = target (today's
    `handle_not_pressed`).
  - The round result still goes to the host only.
  - The early end on all-submitted is now checked every tick, instead of on half-second
    boundaries.
  - Schemas unchanged.
- **Unscrambled:**
  - `max_rounds = 4`, round countdown 20 s public, `round_result_duration = 5 s`.
  - The "unscramble one letter every 2 s" uses elapsed round time (not `time % 2000` on the
    remaining time).
  - Non-submitters get +20 s.
  - `ranks_before`: score descending, then time_taken ascending.

**3b, the elimination conversions.** All three use `elimination = true` and
`end_round_on_timeout = false`; each game drives its own sub-phases with the shared `countdown`:
- **ShellShuffle:**
  - Sub-phases REVEAL → SHUFFLE → GUESS. GUESS expiry calls `end_round()`; all-guessed ends the
    round through the base.
  - `on_round_end` eliminates wrong guesses.
  - `round_result_duration = 4 s`.
  - The host payload's phase field reports ROUND_RESULT while the base is in ROUND_RESULT, so the
    wire stays unchanged.
- **MemoryMixer:**
  - Sub-phases MEMORISE 15 s → GUESS 10 s (submissions accepted) → a highlight tick →
    `end_round()`.
  - The Phase 1 wait-phase is replaced by the base's ROUND_RESULT 5 s.
  - Difficulty is set in `on_round_start`.
  - `eliminated_in_round` replaces `finished_round`.
  - `client_repository[...]` lookups are gone.
- **TeambasedPong:**
  - `end_round_when_all_submitted = false`.
  - Sub-phases ROUND_PREP 5 s → PLAYING ≤ 60 s (a score ends it early) → `end_round()`.
  - `on_round_end` eliminates the losers (a tie eliminates everyone active) and prepares the
    next teams, which the round result shows.
  - `round_result_duration = 3 s`.
  - The `active_players` vector is replaced by the base's elimination flags.

## Recommendation E — LaunchParty: 2 summed rounds (Phase 3c)

- `RoundMiniGame<LaunchPartyPlayer>`:
  - `max_rounds = 2`, `round_result_duration = 5 s`, `result_duration = 10 s`, tick 100 ms.
  - The `practice_round` flag and the `phase` int are deleted.
- `struct LaunchPartyPlayer : RoundPlayer { std::array<int, 2> times; int lag_time; int total; }`.
  - `lag_time` **persists across rounds**: the frontend measures lag only once per minigame,
    because `hasSendLag` in `launchParty/PlayerView.vue` is never reset.
- **Sub-phases:**
  - LIGHTS 4 s, public countdown, with lights derived from elapsed time;
  - WAIT_FOR_GREEN, random 1.5–4 s, **`start_hidden`**;
  - GREEN 5 s, public.
- A false start (pressing in LIGHTS or WAIT) counts as submitted with today's penalty, 5 s +
  wait. No press by the end of GREEN: 10 s.
- `end_round_when_all_submitted = true`. New behaviour: the round ends as soon as everyone has
  pressed, instead of always waiting the full 5 s.
- **Round result:** the existing `LaunchPartyResultPayload` with that round's times. The frontend
  already renders this payload after today's practice round.
- **Final results:** the same payload with **summed** totals. `ranks_before`: total ascending.
- **Schema, additive only:**
  - `LaunchPartyLightsPayload.pratice` stays and is always `false`, so the frontend's practice
    label just disappears;
  - add `round_times: [long]` to `FBLaunchPartyResultPair` for a later per-round breakdown.
  - Known cosmetic issue until a frontend follow-up: the frontend labels any time in
    [5000, 10000) as "false start" and ≥ 10000 as "too late", and summed totals can land in those
    bands.
  - Frontend follow-ups for the frontend plan: show "round X/2" from the wrapper's
    `round`/`max_rounds`, and show the per-round breakdown.

## Recommendation F — compile-time minigame registry (Phase 4, approved finding)

Today, a minigame's existence is spread over the folder name, the filesystem scan, the if-chain,
the includes, the constructor and the `disabled` file:
- `PartySettings` lists `src/minigames` **at runtime, relative to the working directory**
  (`party_settings.cpp:3-33`). That's why the production image copies the source folder
  (`backend/dockerfile`: `COPY --from=build /app/src/minigames /src/minigames`).
- `game.cpp:19-29` is an 11-line if-chain.
- `game.h` includes every minigame header.
- `min_players`/`max_players` are set in each constructor, so a game has to be constructed just
  to be skipped.
- A `disabled` marker file (currently only `unscrambled/disabled`) hides a game outside
  localhost.

Replace all of that with one table:

```cpp
// backend/src/minigames/minigame_registry.h / .cpp: the only file that includes every minigame header
struct MiniGameRegistration {
    const char* key;           // snake_case folder name == settings key
    int min_players;           // mirrored by frontend minigamePlayerBounds.ts
    int max_players;           // -1 = no limit
    bool local_only;           // replaces the `disabled` marker file
    MiniGame* (*create)(Game*);
};
const std::vector<MiniGameRegistration>& minigame_registry();
```

- `PartySettings` builds its list from the registry, filtering `local_only` unless on localhost.
  The `std::filesystem` scan goes away, and the Docker runtime stage stops copying
  `src/minigames`.
- `Game::add_minigames()` loops the registry and checks the player bounds *before* constructing.
  Shuffle and reverse stay as they are.
- `min_players`/`max_players` come out of `MiniGame` and the constructors.
- `game.h` no longer includes the minigames.
- Delete `unscrambled/disabled`; set `local_only = true` for it.
- `scripts/check-minigame-names.mjs` parses the registry instead of the `IsMiniGameEnabled` keys
  in `game.cpp` and the includes in `game.h`, in both directions against the folders. It can now
  read the bounds directly, but keep the bounds comparison a warning: memory_mixer's 1-vs-2
  disagreement still needs a product decision.
- An explicit table is chosen over self-registering static objects (see "Considered and
  rejected").

## Recommendation G — documentation (Phase 5)

Rewrite `.claude/skills/create-minigame-backend/SKILL.md` around the new shape:
- the lifecycle hooks and stages;
- declaring the tick;
- the countdown visibility rule (`start_hidden` for secret durations);
- when to use `RoundMiniGame` and how to define the `Player` struct;
- `send<T>`, `rank_by` and the registry entry;
- writing a scenario (Phase 2c) as the default way to verify a new minigame, both headless and
  live.

Rewrite the `CLAUDE.md` backend sections: the GameState contract, Threading, timers, the
connection-lifecycle sweep wording, "New minigames must be pushed into `Game::add_minigames()`",
and the `disabled` file gotcha. Check `.claude/skills/create-minigame-schemas` for the new
wrapper fields.

From Phase 2b onwards, until Phase 5 lands, put a one-line banner at the top of the backend
skill: "lifecycle changed — follow docs/archive/backend-infrastructure-plan.md".

## Testing strategy

There are three test layers. Each catches what the others can't:

| Layer | What it is | Catches | Deterministic? |
|---|---|---|---|
| **Scenarios** (the owner's idea, adopted 2026-12-02; Phase 2c) | Scripted bot players that live **inside the backend**. A scenario is: a minigame, a seed, player names, timed inputs, and optionally the expected placements. The same scenario runs two ways: headless in doctest at full speed, or live in a dev backend while the real host page (and optionally a phone) watches | Game-logic regressions, through the expected placements. The real frontend views playing exactly the same game on every run | **Fully.** No network on the input path, inputs land on exact ticks, and both the RNG and the game clock are controlled |
| **Unit tests** (doctest) | Small tests of the helpers: `Countdown`, `rank_by`, the union-tag invariant, state transitions | Bugs in the building blocks | Fully |
| **Chaos client + sanitizer builds** (Phase 0) | A small external script using real sockets, run against TSan/ASan builds | Data races, use-after-free, the mutex crash, and the socket/reconnect paths. Scenarios bypass sockets, so they can't cover these | Not needed |

### Phase 0: chaos client, sanitizers, doctest target

1. **A sanitizer build option.** `backend/CMakeLists.txt` gets
   `set(PP_SANITIZER "" CACHE STRING "thread|address|undefined")`, which adds
   `-fsanitize=${PP_SANITIZER} -fno-omit-frame-pointer -g`. TSan and ASan are separate builds;
   both work with Apple clang on arm64.
2. **A revived doctest target** (`Tests`): `backend/tests/*.cpp` plus every `src/**/*.cpp` except
   `main.cpp`. Until Phase 1 the tests can only cover pure functions:
   `Party::send_message` defers through a null `server_loop`, and `PartySettings` scans the
   filesystem relative to the working directory. State-flow tests arrive in 2a, scenarios in 2c.
3. **The chaos client**, in a new `scripts/chaos-client/`. It's deliberately small: no scripts,
   and no checks on outcomes.
   - **Tooling:**
     - TypeScript, run with `npx tsx`, added as a root `devDependency`. Node's built-in type
       stripping can't handle the generated `export enum` / `.js` imports.
     - It imports the generated `frontend/src/flatbuffers/*`.
     - It uses Node ≥ 22's global `WebSocket` (or `ws`).
   - **What it does** (`--game <snake_key> --players N --loops K`):
     - a host plus N bots;
     - the host enables only that game, sets rounds to 1, and starts;
     - the bots answer whatever `GameStateType` they receive with random valid input;
     - the host pauses and resumes at random;
     - one bot drops and resumes;
     - on the last loop, the host leaves (close 4003) mid-minigame.
   - It exits non-zero if the server dies, or if a game doesn't reach the Leaderboard in time.
   - Keep it working through every later phase. All protocol changes in this plan are additive.
4. **Baseline.** Run the chaos client against a TSan build and an ASan build, for every game.
   Record the race count and the top frames, and whether ASan reproduces the destroyed-timer /
   use-after-free on host leave, in the Phase 0 row. This is the "before" picture for Phase 1.

### Prerequisites for determinism (part of the 2b migration recipe)

- **One RNG.** Randomness is spread over about 20 backend files: `std::rand`,
  `std::random_device`, MarbleMania's `time(nullptr)` map seed, and helpers like `wander.cpp` and
  `obstacle_entity.h`. All of it is replaced by `pp::rng()` (new `backend/src/util/random.h`): a
  process-wide `std::mt19937`. It needs no lock after Phase 1, because everything runs on one
  thread. Party ids and `Game`'s minigame shuffle draw from it too.
- **One game clock.** Game logic that reads the wall clock goes through `game->clock_ms()`. In
  live play this returns `steady_clock` time. In a scenario it returns virtual time. The current
  reads:
  - LaunchParty's reaction and lag times (`launch_party_mini_game.cpp:90,108,156,167`);
  - MemoryMixer's `submitted_time` (`memorymixer_player.h:18`, `.cpp:16`,
    `memorymixer_mini_game.cpp:464`);
  - CrazyCounting's `last_changed` (`crazycounting_player.h:17`, `.cpp:20,27,37`);
  - BusinessBailout's `minigame_start_time` (`business_bailout_minigame.cpp:120`).

### Phase 2c: backend-side scenarios

**Scenario definitions are C++**, in `backend/src/dev/scenarios/`: one file per minigame, listed
in a small scenario table.
- **Why C++ rather than JSON:** there's no parser dependency, and inputs are built with the
  minigame's own generated FlatBuffer types. A schema change that breaks a scenario then fails
  the build, instead of silently desyncing.
- **Input helpers** per game (e.g. `launch_party::press()`, `joystick(x, y)`) keep the scenarios
  readable as scripts.

```cpp
struct ScenarioInput {
    int player;     // index into Scenario::players
    int round = 0;  // 0 = relative to the PLAYING start; N = relative to round N's start
    int at;         // ms after that anchor
    std::function<flatbuffers::Offset<MiniGamePayloadType>(flatbuffers::FlatBufferBuilder&)> build;
};
struct Scenario {
    std::string name;                                             // e.g. "launch_party_basic"
    std::string game;                                             // snake_case minigame key
    uint32_t seed;
    std::vector<std::string> players;
    std::vector<ScenarioInput> inputs;
    std::vector<std::pair<std::string, int>> expected_placements; // optional
};
```

**Inputs are anchored to their round.** In round games, "everyone submitted" ends a round early,
so absolute times would shift every later input.

**The `ScenarioDirector`** is owned by `Game` while scenario mode is on. It:
- creates bot `Client`s. With `ws = nullptr`, their sends are no-ops. They're marked
  `scripted`, so the sweep never removes them;
- limits the settings to the scenario's game and 1 round;
- **reseeds `pp::rng()` right before the minigame is constructed.** Minigames draw randomness in
  their constructors, so earlier activity (the lobby, the party id) never changes the outcome;
- on every tick, **before** the state's own tick, injects due inputs through the normal
  `Game::process_input(message, bot)` path. That uses the same parsing as real input, with
  `game->clock_ms()` reporting the input's exact scheduled time.

**Two runners for the same scenarios:**
- **Headless (doctest):**
  - `run_scenario("launch_party_basic")` builds a party with a socket-less host and advances
    tick by tick at full speed until the Leaderboard. Then it asserts `expected_placements`.
    Each game takes milliseconds of CPU, and it runs in the `Tests` binary.
  - A print mode outputs the actual placements, to paste in when writing a new scenario.
- **Live (dev backend):**
  - Start the backend with `PP_SCENARIO=launch_party_basic`.
  - When a host page connects, the backend adds the bots, selects the game, and starts it a
    moment later (or when the host presses Start). The host screen shows the real frontend
    views playing the script in real time.
  - Starting again after the leaderboard replays the identical game.
  - No frontend change is needed. Production never sets the variable.
  - **Optional: mirror a bot on a phone.** A real tab that joins with a bot's name is attached as
    a viewer of that bot: it receives the bot's messages, and its own inputs are ignored. That
    way PlayerViews can be watched too.
  - **Optional:** `PP_SCENARIO_RECORD=<file>` dumps every frame sent to the host. These become
    fixtures for a later backend-free frontend replay route. That's a frontend-plan follow-up.

**Platform note.** The physics games (Box2D, Highway Hustle's map) are deterministic on the same
build and platform. The macOS arm64 build and the Linux Docker build may differ in floating
point. Physics scenarios therefore assert invariants (the game ends, everyone is placed) unless
expected placements are recorded per platform. Non-physics scenarios assert exact placements.

**Scope of 2c:**
- the director, bot clients, clock injection, `PP_SCENARIO`, and the doctest runner;
- **one scenario per minigame (11)**, with expected placements capturing today's behaviour.
  These become the regression baseline for Phase 3.

If a round conversion changes the order of random draws, a scenario's content changes. Re-derive
its expected placements only after watching the live scenario and confirming the game still
behaves correctly.

---

## Findings not taken up (recorded 2026-12-02, owner declined for now)

- **Input validation and host-only checks.**
  - `VerifyMessageBuffer` is commented out in `process_message` (`websocket.cpp:118-121`), and
    union payloads are dereferenced without null checks. One malformed frame from any phone can
    crash the server for every party.
  - `PartyPrep` (start game, settings), `LeaderboardHostSkip` and Pause never check
    `from->isHost`.
- **Party-owned client list and send performance.**
  - Every send scans the global client map (O(players × all clients) per tick).
  - `generate_client_id()` (`client.cpp:48-52`) reuses the lowest free id right away, so a stale
    id can resolve to a new client in another party.
  - uWS `cork` batching isn't used. Phase 1 already removes the per-message `defer` allocation.
- **Release build and server setup.**
  - ~~The production Dockerfile builds `Debug`~~ **Done after Phase 1 (2026-12-08), owner
    request:** the Dockerfile takes a `BUILD_TYPE` build arg, `Release` by default (the published
    images), and `docker-compose-dev.yml` passes `Debug`.
  - `uWS::SSLApp` is used, but Conan's uSockets is built `with_ssl=False`, so it's a plain App;
    `uWS::App` would be honest.
  - The base image is Alpine 3.17.
- **`PartyRepository::CreateParty`** (`party_repository.cpp:8-12`) leaks a heap `Party` and a
  default-constructed `PartySettings`, and copies an owning `Party` by value (a rule-of-three
  violation; it only works because the heap copy is never deleted).
- **`GameStateType: byte`** caps the protocol at 128 minigame payload types; 48 are used today.
  Widening it is a wire-format change. Do it when needed.
- **Frontend `teambasedPong` smoothing** assumes `NETWORK_TICK_MS = 50`, but the backend sends
  every 33 ms. Belongs to the frontend plan.

## Considered and rejected

- **A mutex per party around `process_input`/`update`.** It fixes the minigame-state races, but
  not the object lifetime (detached threads outliving the object they call), and not the
  global-repository races. Those would need a global lock too, with lock-ordering and deadlock
  risk once a timer callback sends while a socket callback holds a party lock. It also keeps 30+
  threads.
- **The owner's idea: a per-party input queue, drained by the party's timer thread.** Close in
  spirit, but:
  - the global repositories are still touched from two threads;
  - the `Message*` points into uWS's receive buffer and is only valid during the callback, so
    every message would need copying;
  - it adds up to one tick of input latency. LaunchParty measures reaction time with
    `steady_clock::now()` when the input is processed, so a 100 ms tick would add 0–100 ms of
    random error;
  - sends would still need a thread-safe route back to the loop.

  The event loop is already a queue, with no added latency.
- **Fixing `ThreadTimer` in place** (atomics, generation counters, joinable threads). It fixes the
  timer bugs but none of the data races.
- **One uSockets timer per `ThreadTimer` or per `Game`.** The kqueue close-during-dispatch hazard
  (Recommendation A), plus many timer objects to manage.
- **A thread per party or a worker pool for game logic.** Not needed at this scale. If CPU ever
  saturates, the scaling path is uWS multi-loop.
- **One global tick rate for everything, or ticks adjustable per phase.** The owner chose a fixed
  rate per state with a 100 ms default.
- **C++20 coroutines to script round flows** (`co_await countdown(5 SECONDS)`). Elegant, but a
  large conceptual jump for human and AI contributors. The template-method round system gets most
  of the benefit.
- **Self-registering minigames** (a static `REGISTER_MINIGAME` object in each `.cpp`). Implicit,
  dependent on initialization order, and invisible to grep and to the check script. An explicit
  table wins.
- **A smart-pointer migration.** Out of scope. Raw `new`/`delete` stays the codebase convention;
  the transition mechanism in 2a makes ownership explicit instead.

## Suggested sequencing

| Phase | Work | Effort | Depends on |
|---|---|---|---|
| 0 | Sanitizers, doctest target, chaos client, baseline | ~1 day | — |
| 1 | `GameLoop` + loop-thread `ThreadTimer` (crash fix) | ~0.5–1 day | 0 |
| 2a | Tick/countdown core, `Message.timer`, transitions, Leaderboard/PartyPrep | ~1 day | 1 |
| 2b | `MiniGame` lifecycle base + 11 mechanical migrations, delete `ThreadTimer` | ~1–2 days | 2a |
| 2c | Backend-side scenarios + one scenario per minigame | ~1.5–2 days | 2b |
| 3a | `RoundMiniGame` + RightOnTime + Unscrambled | ~1 day | 2c (its scenarios are the regression baseline) |
| 3b | ShellShuffle, MemoryMixer, TeambasedPong | ~1–2 days | 3a |
| 3c | LaunchParty, 2 summed rounds | ~0.5 day | 3a |
| 4 | Compile-time registry | ~0.5–1 day | 2b (independent of 3) |
| 5 | Skill and `CLAUDE.md` rewrite | ~0.5 day | 3c and 4 |

Phase 1 can stand on its own: if the work stops there, the crash and the races are still fixed.

## How to verify

- **Before anything (Phase 0):** the TSan and ASan baselines confirm Findings 1 and 2 with real
  reports, not just code reading.
- **After Phase 1:**
  - the TSan run is clean in our code;
  - 50+ host-leave loops under ASan pass;
  - the chaos client passes for all 11 games;
  - the wake-time log stays under budget during a 4-player Box2D game;
  - a manual check on a real phone confirms LaunchParty reaction times look unchanged.
- **After 2a/2b/3x:**
  - doctest flow tests drive `Game::advance` with fake time and socket-less clients. Assert:
    stage order, round counts, early end on all-submitted, elimination end, ranking ties, the
    old state deleted after each transition, and the union-tag invariant;
  - the chaos client passes for every touched game (no crash, Leaderboard reached);
  - **from 2c onwards:** every minigame's scenario passes headless in `Tests`, with the same
    expected placements. The round conversions in 3a–3c must keep each converted game's
    placements unchanged, apart from intended behaviour changes (LaunchParty in 3c rewrites its
    scenario). Each converted game is also watched once live (`PP_SCENARIO=…`) on the real host
    page;
  - after each schema change, frontend `type-check` and `check:minigames` pass;
  - `Message.timer` matches the visible countdowns, and the hidden phases report -1: RightOnTime
    play, LaunchParty wait, BusinessBailout;
  - a manual play-through on a host screen plus 2 phones for each converted game.
- **After Phase 4:** the Docker image builds without `src/minigames`; unscrambled is hidden
  outside localhost and visible on it; `check:minigames` fails when a registry entry is removed
  while its folder still exists.

## Critical files

- `backend/src/util/thread_timer.h`: re-implemented in 1, deleted in 2b.
- New in `backend/src/util/`: `game_loop.h/.cpp`, `countdown.h`, `ranking.h`.
- `backend/src/websocket.h/.cpp`: GameLoop start, heartbeat and sweep.
- `backend/src/party.cpp`: direct sends, `Message.timer` stamping.
- `backend/src/game.h/.cpp`: `advance`, pending transitions, `state_finished`, `add_minigames`.
- `backend/src/game_state.h/.cpp`: the `tick`/`start`/`countdown`/`tick_interval` contract.
- `backend/src/minigames/minigame.h/.cpp`: lifecycle base and `send<T>`.
- New: `backend/src/minigames/round_minigame.h`.
- `backend/src/leaderboard/*` and `backend/src/partyprep/*`: 2a, plus the registry in 4.
- All 11 `backend/src/minigames/*/` games. The references: RightOnTime and Unscrambled
  (fixed rounds), ShellShuffle (elimination with sub-phases), CrazyCounting (simple non-round).
- New: `backend/src/minigames/minigame_registry.h/.cpp`; `backend/dockerfile`.
- `schemes/builder.sh`, plus the new `schemes/shared/StateTimer.fbs` and
  `schemes/minigamedata/LaunchParty/LaunchPartyResultPayload.fbs`.
- `backend/CMakeLists.txt`, `backend/tests/`, new `scripts/chaos-client/`, root `package.json`.
- New: `backend/src/util/random.h` (`pp::rng()`, 2b), the game clock in
  `backend/src/game.h/.cpp` (2b), `backend/src/dev/scenarios/` and the `ScenarioDirector` (2c).
- `backend/src/client.h` (a `scripted` flag) and `backend/src/websocket.cpp` (the sweep skips
  scripted clients; `PP_SCENARIO` live mode on host connect).
- `scripts/check-minigame-names.mjs`, `CLAUDE.md`, `.claude/skills/create-minigame-backend/SKILL.md`.

---

## Appendix: Phase 0 baseline (2026-12-04)

The "before" picture for Phase 1. Measured on macOS 27.2 arm64, Apple clang 21, Debug builds,
from the code at commit `331be79` plus the Phase 0 tooling (which changes no game code).

### How it was measured

```bash
cd backend
cmake -S . -B build-tsan -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug -DPP_SANITIZER=thread
cmake -S . -B build-asan -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug -DPP_SANITIZER=address,undefined
cmake --build build-tsan && cmake --build build-asan
cd ..
# 4 bots, 2 loops per game: loop 1 finishes, loop 2 ends with the host leaving mid-minigame
CHAOS_ARGS="--players 4 --loops 2 --timeout 180" scripts/chaos-client/sanitizer-run.sh backend/build-tsan backend/build-tsan/chaos-logs
CHAOS_ARGS="--players 4 --loops 2 --timeout 180" scripts/chaos-client/sanitizer-run.sh backend/build-asan backend/build-asan/chaos-logs
# Host-leave stress: 10 fresh parties per game, host leaves 0-12 s into the minigame (110 leaves)
CHAOS_ARGS="--players 4 --loops 10 --host-leave every --leave-window 12 --timeout 180" \
  scripts/chaos-client/sanitizer-run.sh backend/build-asan backend/build-asan/chaos-logs-hostleave
# Re-print any run's summary (report counts and top sites) from its logs:
scripts/chaos-client/sanitizer-run.sh --summarize backend/build-tsan/chaos-logs
```

The runner sets `halt_on_error=0`, so one run collects every report, and wraps itself in
`caffeinate`: a sleeping Mac froze both the backend and the client and made games time out.

**Production image check.** I built the Docker image (`docker build backend/`: Alpine/musl gcc, Debug,
no sanitizers) and ran it on port 17899. That was 10 fresh containers, each running one chaos game with
`--players 3 --leave-window 12` and the host leaving mid-minigame.

### Results

| Game | TSan races | ASan, normal run | ASan, 10 host leaves |
|---|---|---|---|
| business_bailout | 15 | 0 | 1 |
| crazy_counting | 9 | 14, **server crashed** (SEGV) | 3 |
| highway_hustle | 14 | 0 | 3 |
| marble_mania | 9 | 0 | 1 |
| memory_mixer | 14 | 0 | 1 |
| rps_bracket | 12 | 0 | 3 |
| launch_party | 9 | 0 | 1 |
| right_on_time | 6 | 0 | 1 |
| unscrambled | 8 | 0 | 1 |
| shell_shuffle | 7 | 0 | 1 |
| teambased_pong | 7 | 1 | 3 |

- **TSan:** 110 reports in total: 108 data races and 2 "data race on vptr". Every game played
  through to the leaderboard on the plain, TSan and ASan builds.
- **UBSan:** 8 reports in every run, all the same pre-existing issue (see below).
- **Production image: 8 of 10 host leaves crashed the whole server** (exit 139, SIGSEGV), for
  every party on it. The macOS plain build survived all 11 of its host leaves. Freed memory
  stays mapped there, which is why the crash looked rare on the dev machine.

### What the reports show

1. **The mutex error is the host-leave use-after-free (Finding 1, confirmed).**
   - In all 11 games, a detached timer thread in `ThreadTimer::threadProcessInterval`
     (`thread_timer.h:57-70`) reads its `ThreadTimer` after `~<Game>_MiniGame` has freed it.
   - In CrazyCounting, the zombie timer even runs `send_entities` on the freed minigame
     (`crazycounting_mini_game.cpp:118-133`, freed at `:21-28`). That SEGV killed the ASan
     server just after its run.
2. **TSan race categories.** "a ↔ b" means two code sites that touched the same memory from
   different threads, one of them a timer thread.
   - **`ThreadTimer` internals, in every game.** These are the unsynchronised `active`, `paused`
     and `timeout_time_left` fields: `pause` (`:35-36`) ↔ `threadProcessInterval` (`:61`), and
     `clear` (`:126`) ↔ `setInterval` (`:107`) or `threadProcessInterval` (`:57`).
   - **Minigame state, timer `update`/`send_*` ↔ loop `process_input` (Finding 1.3):**
     - business_bailout `:179` ↔ `:228`
     - crazy_counting `send_entities:124` ↔ `CrazyCounting_Player::submit`
     - highway_hustle `HighwayHustle_Map::update:85` ↔ `update_player_velocity:46`, plus the
       `Moving_Entity` joystick fields
     - marble_mania `AllPlayersReady` ↔ `SetPlayerReady`
     - memory_mixer `hasSubmitted` ↔ `process_input:463`
     - right_on_time `update:130` ↔ `process_input:205`
     - shell_shuffle, teambased_pong (`calculate_team_input:123` ↔ `process_input:362`) and
       unscrambled (`update:128/192` ↔ `process_input:214/216`)
   - **Destructor ↔ timer callback:** crazy_counting `~:28` ↔ `update:225`, and unscrambled
     `~:20` ↔ `update:143`.
   - **`Game::nextGameState` (`game.h:45/49`) ↔ `Game::process_input` (`game.cpp:58`)**, the
     `current_gamestate` reassignment from Finding 1.4.
   - **Not observed:** the global `client_repository` iteration races (Finding 1.1/1.2). They
     need a join, resume insert or sweep at the same moment as a timer-thread send, and the
     chaos client never joins mid-game. They still follow from the code.
3. **Finding 3's out-of-bounds read is confirmed.** There's a `heap-buffer-overflow` in
   `CrazyCounting_Player::get_count`, reached from `getMinigameResult`
   (`crazycounting_mini_game.cpp:244`) with 4 players.
4. **New finding: misaligned FlatBuffers reads (UBSan, pre-existing, low severity).**
   - Every incoming message is parsed straight out of uWS's receive buffer, which isn't 4-byte
     aligned: `GetMessage` in `websocket.cpp:116`, the first string read in `partyprep.cpp:33`.
   - It's technically UB but harmless on arm64/x86.
   - It belongs with "Input validation" under "Findings not taken up". Copying into an aligned
     buffer (or turning on `VerifyMessageBuffer`) would address both.

### Targets for Phase 1

- **TSan run:** no reports in our code. Today there are 110.
- **ASan host-leave stress (the command above, 110 host leaves):** **zero ASan reports**. With
  `halt_on_error=0` the macOS server already "survives 50+ runs" today, so survival alone
  proves nothing. Count the reports.
- **Production image host-leave loop:** 0 of 10 crashes. Today 8 of 10 crash.
- **CrazyCounting's out-of-bounds read stays until 2b.** It isn't a threading bug, and `rank_by`
  fixes it. Expect that one ASan report in the normal crazy_counting run until then.
- **UBSan's 8 misaligned reads are expected noise** until input handling is taken up.

## Appendix: Phase 1 results (2026-12-04)

The same machine, builds and commands as the Phase 0 baseline, with the logs in
`backend/build-tsan/chaos-logs-phase1`, `backend/build-asan/chaos-logs-phase1` and
`backend/build-asan/chaos-logs-hostleave-phase1`.

| Check | Phase 0 | Phase 1 |
|---|---|---|
| TSan, 11 games × 2 loops | 110 reports | **0** |
| ASan, normal run | crazy_counting 14 reports + server SEGV, teambased_pong 1 | only crazy_counting's known out-of-bounds read (`crazycounting_player.cpp:32`, fixed by `rank_by` in 2b) |
| ASan host-leave stress, 110 leaves | reports in all 11 games | **0** |
| UBSan | 8 misaligned reads per run | the same 8 (expected noise) |
| Production image, 10 host leaves (`--players 3 --leave-window 12`, one game per fresh container) | 8 of 10 crashed (exit 139) | **0 of 10** |
| Games reaching the leaderboard | 11/11 | 11/11 on TSan, ASan and the plain build |
| `ThreadTimer`s still registered after a party ends | not measurable | 0 after all 141 party ends (121 sanitizer + 20 Docker) |

**Wake times** (the "slow wake" log, > 10 ms). On the plain Debug build, full 4-player games of
marble_mania, teambased_pong, highway_hustle and memory_mixer gave 5 slow wakes in total, 11–16 ms.
That's about one per game, each with a single timer registered: a one-off hitch, most likely
when the intro timer starts the game and sets up its world or map. No steady-state tick went over
10 ms. The sanitizer builds log 1–6 per game (worst 68 ms under ASan), as expected given how much
slower those builds are. The production image has been a Release build since 2026-12-08 (see
"Phase 1 follow-ups" below).

The Docker check is a scratch loop: `docker build -t pp-backend-phase1 backend/`, then for each of
10 games a fresh `docker run -d -p 17899:7899 pp-backend-phase1`,
`npm run chaos -- --url ws://localhost:17899 --game <game> --players 3 --leave-window 12`, and
`docker inspect` for the container state 3 s later.

## Appendix: Phase 1 follow-ups (2026-12-08)

Two owner-requested changes after Phase 1. The server runs on a Raspberry Pi and should only do
work when someone hosts or plays.

**Idle cadence** (`util/game_loop.h/.cpp`):
- The loop timer wakes every `LOOP_RESOLUTION` (5 ms) only while at least one `ThreadTimer` is
  registered, which means a minigame or leaderboard is running. Otherwise it wakes every
  `IDLE_RESOLUTION` (1 s), just for the sweep and heartbeat tasks. That covers an idle server,
  lobbies, and paused games, whose timers are unregistered while paused.
- `GameLoop::add` switches back to 5 ms right away, so no timer is ever late because the loop was
  idling. Leaving fast mode happens at the end of a wake that leaves no timers.
- The switch is a `us_timer_set` on the same never-closed timer, which is safe on both backends:
  - epoll: uSockets reads the timerfd before calling the callback, and the repeated
    `EPOLL_CTL_ADD` fails harmlessly;
  - kqueue: `EV_ADD` modifies the existing kevent.
- `GameLoop::resolution()` is unit-tested. Phase 2a has to keep this rule; see Recommendation B.

**Release production image** (`backend/dockerfile`):
- A `BUILD_TYPE` build arg, `Release` by default. The publish workflows pass none, so the published
  images are Release; `docker-compose-dev.yml` passes `Debug`.
- Release defines `NDEBUG`, so the loop-thread asserts only run in Debug builds. None of them has
  side effects.
- The image went from 45.5 MB to 22.7 MB.

**Measured** on the Release image (Docker Desktop, linux/arm64, the Pi's architecture). Wake-ups
are the loop thread's voluntary context switches over 10 s:

| Check | Always-5 ms loop (Debug) | Idle cadence + Release |
|---|---|---|
| Wake-ups/s, idle, no parties | 198 | **1** |
| Wake-ups/s, idle after a game | 198 | **2** |
| Wake-ups/s, during a 4-player marble_mania | 204 | 153 (the chaos client's random pauses idle the loop) |
| 11 games: one full game + a host leave each, fresh container | — | 11/11 pass, 0 crashes, 0 timers left after every party end |
| Slow wakes (> 10 ms) | 11–16 ms once per game (plain Debug, macOS) | 3 across 12 games: 11–19 ms, one-offs with a single timer registered |

## Appendix: Phase 2 results (2026-12-11)

The same machine and commands as Phase 1, with the parallel runner from Step 0. Logs are in
`backend/build-tsan/chaos-logs-2b`, `backend/build-asan/chaos-logs-2b` and
`backend/build-asan/chaos-logs-hostleave-2b`.

| Check | Phase 1 | Phase 2 (2a + 2b) |
|---|---|---|
| TSan, 11 games × 2 loops | 0 | **0** |
| ASan, normal run | only crazy_counting's out-of-bounds read | **0** (fixed by `rank_by`) |
| ASan host-leave stress, 110 leaves | 0 | **0** |
| UBSan | the known 8 misaligned reads | the same 8 (flatbuffer reads in `PartyPrep::process_input` and `process_message`) |
| Games reaching the leaderboard | 11/11 | 11/11 on TSan, ASan, the host-leave run and the production image |
| Timers still registered after a party ends | 0 | 0 after all 187 party ends (44 sweep + 121 host-leave + 22 Docker) |
| Production image (Alpine gcc, Release): builds, then one game with a host leave per minigame, a fresh container each (`--players 3 --leave-window 12`) | 0 of 10 crashed | builds; 11/11 pass, 0 crashed |
| Wall clock, TSan + ASan sweep | ~20 min (sequential) | **162 s** (side by side, 6 games at a time each); the host-leave run took 141 s |
| `tests/` | 7 cases | 39 cases, plain and ASan; the idle playthrough of all 11 games takes under a second |

**Slow wakes:** 17 across both sanitizer sweeps, worst 63 ms under ASan. That's in line with
Phase 1's sanitizer numbers (1–6 per game, worst 68 ms). The plain build wasn't measured again.

## Appendix: Phase 3 results (2026-12-14)

All six round games run on `RoundMiniGame<Player>`:
- fixed rounds: RightOnTime, Unscrambled, LaunchParty;
- elimination: ShellShuffle, MemoryMixer, TeambasedPong.

Every minigame sends through `send<T>`, so every frame carries `round`/`max_rounds`. The measurements
below are from the end of Session 2, on the same machine and with the same commands as Phase 2. The
logs are in `backend/build-tsan/chaos-logs`, `backend/build-asan/chaos-logs` and
`backend/build-asan/chaos-logs-hostleave`.

| Check | Phase 2 | Phase 3 |
|---|---|---|
| TSan, 11 games × 2 loops | 0 | **0** |
| ASan, normal run | 0 | **0** |
| ASan host-leave stress, 110 leaves | 0 | **0** (11/11 games) |
| UBSan | the known 8 | the same 8 (`PartyPrep::process_input`, `process_message`) |
| Games reaching the leaderboard | 11/11 | 11/11 on TSan and ASan, plus 3/3 of the converted games against the image |
| Timers still registered after a party ends | 0 | 0 after every party end (44 in the sweeps, 6 against the Docker image, 121 in the host-leave run) |
| Production image (Alpine gcc, Release) | builds; 11/11 | builds with no compiler warnings; teambased_pong, shell_shuffle and memory_mixer pass with a host leave |
| `tests/` | 39 cases | 61 cases, plain and ASan/UBSan. New: `round-minigame-test` and "Scenarios under other seeds" |
| Scenario placements | the 2c baseline | unchanged for all five games converted without a planned scoring change. `launch_party_basic` was rewritten for the summed rounds (3c) |

**Slow wakes:**
- 94 across both sanitizer sweeps, against 17 in Phase 2. The worst was 54 ms, against 63.
- They're spread over all 11 games, including those Phase 3 didn't touch. Most are in
  RightOnTime (11/12) and Unscrambled (9/8).
- That fits machine load more than this change: those games send no more than they did before
  Phase 3. The plain build wasn't measured. Worth a look if live play feels choppy.

## Appendix: Phase 4 results (2026-12-14)

The same machine and commands as Phase 3. The logs are in `backend/build-tsan/chaos-logs-phase4` and
`backend/build-asan/chaos-logs-phase4`.

| Check | Phase 3 | Phase 4 |
|---|---|---|
| TSan, 11 games × 2 loops | 0 | **0** |
| ASan, normal run | 0 | **0** |
| UBSan | the known 8 | the same 8 (the `PartyPrep::process_input` site moved from line 33 to 39 with the Start check) |
| Games reaching the leaderboard | 11/11 | 11/11 on TSan and ASan |
| Timers still registered after a party ends | 0 | 0 after all 44 sweep party ends, and after the 4 against the Docker image |
| `tests/` | 61 cases | 66 cases, plain and ASan/UBSan, also run from `/`; scenario output identical to before |
| Production image (Alpine gcc, Release) | builds with no warnings | builds with no warnings; the runtime stage holds only the binary (no `src/minigames`) |
| `local_only` against the image | — | through `localhost`, unscrambled is offered and plays through a host leave; through `127.0.0.1`, it isn't offered, and the other 10 are |
| Slow wakes, both sweeps | 94 | 20 |
