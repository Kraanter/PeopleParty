# People Party — Known open bugs

*Started 2026-12-15 with the bugs that phase T1 of `docs/test-infrastructure-plan.md` found and
didn't fix.*

This file lists the bugs that are known and not yet fixed, in the backend and the frontend. The rule
for when a bug goes here is in `CLAUDE.md`, under "Bugs you find": fix it in the same session if
it's small and inside the task, otherwise add it here.

**How to use it:**
- **Add** a bug when a session finds one it doesn't fix, however it was found: a test, a scenario, a
  review or reading code. Mention it in that session's final report.
- **Write each entry so it's enough on its own** to start a bug-fixing session, using the format
  below.
- **Order:** most harmful first. Number the entries again when one is added or removed; code
  comments refer to an entry by game and title, not by number alone.
- **Remove** a bug's entry once it's fixed (git history keeps it), and do the clean-up its "When
  fixed" line lists.
- **Not here:** a screen failing a frontend visual check. It goes in that suite's known-issues ledger
  (`frontend/tests/visual/known-issues.json`).
- **References** name functions rather than line numbers, so they stay true as the code moves.

**Entry format:**

```markdown
## N. <game or area>: <what goes wrong, in a few words>

- **Impact:** high / medium / low / none today (latent), and who notices it.
- **Where:** the files and functions.
- **What happens:** the mechanism, step by step.
- **How it was found:** the test, scenario, review or session.
- **How to see it:** the steps, scenario or test that shows it.
- **Fix idea:** one or more, with what each would touch.
- **When fixed:** tests, scenarios, exceptions, comments and docs to update.
```

---

## 1. rps_bracket: wrong placements when a later round finishes first

- **Impact:** high. Players get the wrong placements, and so the wrong leaderboard points, in normal
  play. It can happen in any party of 5 or more.
- **Where:** `backend/src/minigames/rps_bracket/rps_bracket_minigame.cpp`, in `evaluate_match()` and
  `getMinigameResult()`.
- **What happens:**
  - Every decided match pushes its loser onto the `minigame_result` stack.
  - `getMinigameResult()` pops the stack and hands out placements by position: the champion 1, the
    next 2, the next two 3, the next four 5, and so on. So it assumes losers were pushed round by
    round.
  - That isn't always true. Each match has its own timer, so one half of the bracket can play its
    round-2 match while a round-1 match in the other half is still going. That happens after a tie
    (a replay) or when a player doesn't answer (the match only ends at its timeout).
  - When it happens, the late round-1 loser is popped before a round-2 loser. The two swap placement
    groups: the round-1 loser places 3rd, the round-2 loser 5th.
  - With 4 players it can't happen (the final waits for both semi-finals). From 5 players the bracket
    has 3 or more rounds.
- **How it was found:** writing `rps_bracket_crowd`. That scenario avoids the bug on purpose: the
  lower roster index always wins (paper against rock, so no ties) and every bot answers (the comment
  above `rps_bracket_crowd()` in `backend/src/dev/scenarios/rps_bracket.cpp`). The idle stress runs
  don't hit it either, because they decide every match on the same tick.
- **How to see it:**
  - Write a scenario with 8 players.
  - In round 1, make one match tie once (both pick ROCK, then decide it), while the other three
    matches decide at once.
  - Check that the bracket's other half finishes its round-2 match before the replay ends.
  - The loser of the replayed match then gets placement 3.
- **Fix idea:**
  - Record the bracket round in which each loser was knocked out, instead of relying on push order.
    The match index tells you the round: matches are a heap-ordered array, with the final at index 0.
  - Then rank by that round with `rank_by` (`util/ranking.h`): knocked out later is better, and
    losers of the same round share a placement.
  - Players removed from the party (the forfeit branch) follow the same rule.
- **When fixed:**
  - Add a scenario with a tie and an idle bot.
  - Consider letting `rps_bracket_crowd` have idle bots again, and re-record its placements
    (`PP_SCENARIO_PRINT=1`).
  - Drop the warning comment above `rps_bracket_crowd()`.

## 2. teambased_pong: team prep sends both rosters to every phone every tick

- **Impact:** medium. At 16 players each phone receives 25 920 B/s, more than three times the
  player budget of 8 000 B/s (`docs/ui-requirements.md` §7). The server sends 441 KB/s for that one
  party. Traffic grows with the square of the party size, and on weak mobile networks it can cause
  lag.
- **Where:** `backend/src/minigames/teambased_pong/teambased_pong_minigame.cpp`.
  `update_round_prep_phase()` calls `send_round_prep_update()` on every tick, which is every 33 ms.
  That sends a `TeambasedPongRoundPrepPayload` with both team rosters (every name) and `time_left`
  to all clients.
- **Why it's sent every tick:** the host's prep screen shows a countdown from the payload's
  `time_left` ("Starting in …s", `frontend/src/components/teambasedPong/HostView.vue`). The rosters
  never change during prep.
- **How it was found:** the playability stats in `backend/tests/scenario-test.cpp`. The test lets
  teambased_pong go over the player peak through `PLAYER_PEAK_EXCEPTIONS`, and the spec §7 records
  it as a known exception.
- **Fix ideas:**
  - *Backend only:* send the prep payload to players once when prep starts, then again only if a
    roster changes or for a resumed client (`client_resumed`). Keep sending it to the host, at most
    when the shown second changes. This alone brings the phones under budget.
  - *Cleaner, but it touches the frontend:* send the prep payload once to everyone, and have
    `HostView.vue` count down from the shared `Message.timer`. The prep countdown already runs on
    `countdown`, so the timer is in every message.
- **When fixed:**
  - Remove `"teambased_pong"` from `PLAYER_PEAK_EXCEPTIONS`; if the set is then empty, remove the
    set.
  - With the owner's approval, remove the exception from spec §7.
  - Check the new numbers with `PP_SCENARIO_PRINT=1 ./build/Tests -tc=Scenarios
    -sc=teambased_pong_crowd`.

## 3. frontend: on iPhone the join form can break when the stylesheet loads late

- **Impact:** medium, but rare. A player on iOS (any WebKit browser) whose page gets its stylesheet
  later than its scripts sees the join form without a name field, and can't join until they reload.
  On the host page nothing breaks visibly, but the Naive UI theme gets empty colours for the whole
  visit. How often it happens on real networks is unknown. In the visual suite, under load, it
  hits about one WebKit page start in 60 to 90 (1 of the 92 in T3's last full run).
- **Where:** `frontend/src/stores/colorStore.ts` (`colorPalette`, `getCSSColorPallette()`),
  `frontend/src/App.vue` (`themeOverrides`), and the order of the built `index.html` (the entry
  `<script type="module">` comes before the stylesheet `<link>`).
- **What happens:**
  - WebKit runs a module script as soon as it and its imports have loaded, without waiting for
    pending stylesheets. Chromium waits. Putting the `<link>` first doesn't change this in WebKit.
  - `App.vue` reads `colorPalette` during setup. `getCSSColorPallette()` reads the `--color-*`
    custom properties with `getComputedStyle`; before `main.css` applies they are empty strings.
  - `themeOverrides` is a plain object built once, so Naive UI gets `primaryColor: ''` for the
    whole visit, and `colorPalette` (a computed that depends only on the route name) keeps the empty
    values until the route changes.
  - When the join form renders its name field (`NInput`), Naive UI derives colours from
    `primaryColor` and throws `[seemly/rgba]: Invalid color value .`. The field never appears.
- **How it was found:** a full run of the visual suite in phase T3 (`docs/test-infrastructure-plan.md`)
  reported the error as H5 on `business_bailout_crowd`'s lobby at `iphone-15`, on the one page start
  the harness had to retry. Probes in Playwright WebKit confirmed the mechanism.
- **How to see it:** in Playwright WebKit, against `npm run preview`, route
  `**/assets/index-*.css` with a 300 ms delay and open `/join?code=1234`: the code boxes render, the
  name field doesn't, and the console shows the error. Chromium is fine at any delay.
- **Fix idea:**
  - Don't read the palette from CSS at startup. Keep the colours as constants in TypeScript and
    write the custom properties from them (the store already writes them in its `watch`), so the
    stylesheet's order no longer matters.
  - Or make `themeOverrides` a `computed` and recompute `colorPalette` once the stylesheet has loaded,
    with fallbacks for empty values. That is more moving parts.
- **When fixed:** in `frontend/tests/visual/driver.ts`, `openJoinForm` stops moving a retried start's
  page errors into its note (the comment above it points here). Check that no run's notes show a
  "the name field never appeared" retry any more.

## 4. shell_shuffle: the round result shows earlier eliminations as this round's losers

- **Impact:** low to medium. Everyone in the room sees it on the host screen, in every round after
  the first. A player knocked out in an earlier round gets the same red ✗ chip as someone who lost
  just now, so the room can't tell who just went out. With 16 players the ✗ row grows every round.
- **Where:** `backend/src/minigames/shell_shuffle/shell_shuffle_mini_game.cpp`, in `on_round_start()`
  and `send_round_result_to_host()`; `frontend/src/components/shellShuffle/ShellShuffleGameView.vue`,
  in `roundResultRows`.
- **What happens:**
  - `on_round_start()` sets `was_correct = false` and `guessed_cup = -1` for every player in
    `players`, the eliminated ones included (`RoundMiniGame` keeps an eliminated player in the map;
    only a removed one is erased).
  - `send_round_result_to_host()` sends a `FBShellShuffleRoundPlayerResult` for every player in the
    map. The table has no field that says a player was already out (`name`, `was_correct`,
    `guessed_cup`), and `guessed_cup = -1` also means "didn't guess in time".
  - `roundResultRows` keeps every row with `!was_correct`, so each earlier elimination shows as a
    ✗ chip again.
- **How it was found:** reading the code for the §3 screen table of phase T3
  (`docs/test-infrastructure-plan.md`). No visual check can see it: the names are on screen, only
  their meaning is wrong.
- **How to see it:** run `PP_SCENARIO=shell_shuffle_crowd` and watch the round results from round 2
  on: the bots knocked out in round 1 are listed with ✗ again.
- **Fix idea:**
  - In the backend, send only the players who were still in at the round's start (or add an
    `eliminated_before: bool` field to `FBShellShuffleRoundPlayerResult` and skip those rows in
    `roundResultRows`). The first needs no schema change.
- **When fixed:** re-run `shell_shuffle_basic` and `shell_shuffle_crowd` (their frame digests change
  if the payload does) and re-check the round-result sheets of the visual suite.

## 5. marble_mania: marbles still overlap at release from 25 players

- **Impact:** low to medium. It only shows in big parties where players don't move their marble.
  marble_mania has no `max_players`, so such a party can play it.
- **Where:** `backend/src/minigames/marble_mania/marble_mania_map.cpp`, in
  `MarbleManiaMap::CreatePlayers()` and `separateMarbles_()`.
- **What happens:**
  - *At spawn:* marbles are placed in 6 columns, all at the same y. From the 7th player on, a marble
    spawns exactly on top of an earlier one, so until players move them the host sees stacks of 2 or
    3 marbles. Overlap during placement is allowed by design.
  - *At release:* `separateMarbles_()` spreads overlapping marbles apart. Marbles whose centres
    coincide are split sideways, and marbles at the same y can only push each other sideways. So
    marbles nobody moved are spread along one row of the drop zone (770 wide, marbles 30 across).
  - *Where it breaks:* that row runs out of room, and the 32 iterations run out, from 25 marbles.
    Replaying the algorithm with idle marbles gives:

    | Idle marbles | Overlapping pairs left | Closest centres |
    |---|---|---|
    | 24 | none | 30 |
    | 25 | 6 | 28.1 |
    | 32 | 23 | 15.5 |

    (The replay is in Python, in doubles. The C++ uses floats, so the numbers may differ slightly.)
  - *What follows:* Box2D then resolves the overlap in a single step. The function's own comment
    says this can shove a marble through a side wall. `keepMarblesInBounds_()` is the safety net
    that keeps a marble's centre inside the walls, but the start is still a jumble.
- **How it was found:** reviewing the T0 audit's risk ("marbles overlap from about 26 players") while
  writing this list. The ×32 idle run in `backend/tests/minigame-idle-test.cpp` passes because the
  game still ends and places everyone; nothing checks the start positions.
- **Fix idea:**
  - Spawn in a grid that uses the drop zone's height too (several rows), so marbles never start on
    top of each other.
  - Let `separateMarbles_()` push stacked marbles apart diagonally, not only sideways.
  - Add a check that no two marbles overlap after release at 32 idle players. This needs a small
    read accessor on the map, or a check on the host frame.
- **When fixed:** re-record `marble_mania_basic` and `marble_mania_crowd` if their placements move.
  Both are `physics` scenarios, recorded on macOS arm64.

## 6. right_on_time: the final results call the total "Average" and mislabel "Not pressed"

- **Impact:** low. Everyone sees it at the end of every game, on the host and on every phone, but
  the placements are right. The "Average" column shows the sum of the three rounds (three times the
  average). On the host, a round a player missed shows that round's target ("14.0s") instead of
  "Not pressed", and a perfect stop (0 ms off) would show "Not pressed".
- **Where:** `backend/src/minigames/right_on_time/right_on_time_mini_game.cpp`, in `on_round_end()`
  and `send_results()`; `schemes/minigamedata/RightOnTime/RightOnTimeResultPayload.fbs`
  (`FBRightOnTimeResultPair.average_diff_time`); the Results view of
  `frontend/src/components/rightOnTime/HostView.vue` and `PlayerView.vue`.
- **What happens:**
  - `on_round_end()` sums the absolute diffs into `total_diff`, and `send_results()` sends it in the
    field `average_diff_time`. Both views print it under "Average".
  - A missed round gets `diffs[round - 1] = target` (it costs the whole target). The final payload
    carries only the diffs, not the targets or a "missed" flag.
  - HostView's Results show "Not pressed" when a round's diff (or the total) is `0`: never for a
    missed round, and for a stop exactly on the target.
- **How it was found:** triaging right_on_time's visual-suite ledger entries (the verify-ui skill),
  on the host sheet of `host/minigame/RightOnTimeResult/r3`: in `right_on_time_basic` Ann is
  0.1 s off in every round and her "Average" is 0.3s; Dan, who misses round 2, shows "14.0s" there.
- **How to see it:** `npm run test:visual -- --game right_on_time --fixture basic --role host` in
  `frontend/`, then open
  `test-results/visual/sheets/right_on_time_basic/host/host__minigame__RightOnTimeResult__r3.png`;
  or watch `PP_SCENARIO=right_on_time_basic`.
- **Fix idea:**
  - Decide (owner) whether the column is the total, which the ranking uses, or the average. For the
    total, relabel it "Total" in both views and rename the field `total_diff`; for the average,
    send `total_diff / 3`, and keep ranking by the total.
  - Mark a missed round explicitly: a `missed` flag per round in `FBRightOnTimeResultPair` (or the
    round targets in the payload), and show "Not pressed" from that, never from a diff of `0`.
- **When fixed:** rebuild the schemas; re-run `right_on_time_basic` and `right_on_time_crowd` (their
  frame digests change with the payload); re-check the `RightOnTimeResult` sheets of the visual
  suite, host and players.

## 7. crazy_counting: the host never shows the last submitter

- **Impact:** low. When every player submits before the timer runs out, the host's "Submitted" list
  never gets the last one; the results screen follows at once, so it shows for a moment at most.
- **Where:** `backend/src/minigames/crazy_counting/crazycounting_mini_game.cpp`, in `on_tick()`.
- **What happens:**
  - `process_input()` marks the player submitted and sends only that player's own update.
  - The next `on_tick()` finds every player submitted and calls `end_game()` and returns, before
    `send_entities()`, which is the only send that carries the submitted names to the host.
- **How it was found:** reading the code for the §3 screen table of phase T3
  (`docs/test-infrastructure-plan.md`). Neither scenario shows it: in both, someone never submits,
  so the game runs its full 30 s.
- **How to see it:** play a party in which every player submits early; the host's list stops one name
  short before the results.
- **Fix idea:** call `send_entities()` before `end_game()` on the all-submitted path, or use
  `end_game(linger)` so the last frame (with every name) stays up for a moment.
- **When fixed:** a scenario in which everyone submits (its frame digest pins the last host frame),
  and check the host sheet of `CrazyCountingHostEntities` in the visual suite.

## 8. highway_hustle: start lane read out of bounds above 12 players

- **Impact:** none today. It's a latent bug: the registry caps the game at 12 players
  (`.max_players = 12` in `backend/src/minigames/minigame_registry.cpp`), so it can't trigger. It
  becomes undefined behaviour the moment that cap is raised.
- **Where:** `backend/src/minigames/highway_hustle/highway_hustle_map.cpp`, in
  `HighwayHustle_Map::create_players()`.
- **What happens:** each player's `car_type` is their index, and it also picks the start position.
  Indexes 0–5 use `y_positions[car_type]` and 6–11 use `y_positions[car_type - 6]`. `y_positions`
  has 6 lanes, so a 13th player reads `y_positions[6]`, past the end of the vector. There are also
  only 12 car colours/sprites (`moving_entity.h`).
- **How it was found:** the stress column work. highway_hustle's `players_stress` is 0 because of
  the cap.
- **Fix idea:** before raising the cap, give extra players more start columns (x) and wrap the lane
  index (`car_type % 6`). Also decide how the frontend shows more than 12 cars.
- **When fixed:** set highway_hustle's `players_stress` in `backend/tests/minigame-test-cases.h` to
  the new cap (or 32), and consider a 16-player `highway_hustle_crowd`.

## 9. visual suite: H3 counts a cut-off name as reachable inside a scroll container that can't scroll

- **Impact:** low. H3 passes some §3 screens on which names are cut off and can't be reached. Each
  case seen so far also fails H2 on the same screen, so the backlog has those screens, but under
  the wrong check. A future fix that removes the H2 cause in another way could leave the names
  unreachable with every check green.
- **Where:** `frontend/tests/visual/audit.ts`, `scanName`: a name that isn't visible and whole gets
  the state `scroll` (reachable, rule H3(c)) when **any** clipping ancestor is a scroll container
  on screen.
- **What happens:**
  - right_on_time's round and final results put their rows in an `NScrollbar` without a bounded
    height. The scroll container grows with its rows, so it never scrolls.
  - GameManager's `overflow-hidden` box, further out, cuts the rows: at 16 players, 9 to 14 rows
    are off screen on the host's round and final results and on the player's final results.
  - `scanName` sees the `NScrollbar` container among the name's clips and counts the name as
    reachable, though that container isn't what hides it.
  - The spec's H3(c) says only "inside a scroll container"; it doesn't say the container must be
    the one that hides the name.
- **How it was found:** T4's dry run of the `verify-ui` skill: a fresh agent triaging right_on_time
  found the cut rows on the sheets with H3 green.
- **How to see it:** `npm run test:visual -- --game right_on_time --fixture crowd` in `frontend/`,
  then open `test-results/visual/sheets/right_on_time_crowd/host/host__minigame__RightOnTimeRoundResult__r1.png`:
  H2 is marked, H3 isn't, and the later rows aren't on screen.
- **Fix idea:** count H3(c) only when the scroll container itself is the clip that hides the name:
  the name's line box is cut by that container and not by a clip outside it. Prove it with an
  `audit.spec.ts` case (a name in an unbounded scroll container inside a clipping box must fail).
  It changes how a §5 check reads the spec, so it needs the owner's approval first. It will add
  NEW H3 results in right_on_time and possibly other games, to be triaged.
- **When fixed:** run `--game audit`, then an unfiltered run; record and triage the NEW H3 results
  (`verify-ui`); note the check change in the current phase row.

## 10. visual suite: the spec's H2 wording doesn't match its check

- **Impact:** none today (latent). The H2 check already uses a corrected rule, so no result is
  wrong. Someone who builds or reviews a check from the spec's text would get results that depend on
  the browser engine.
- **Where:** `docs/ui-requirements.md` §5, the H2 row; `frontend/tests/visual/audit.ts`, the H2
  block (`reaching`).
- **What happens:**
  - The spec says a box with `overflow: hidden` or `clip` fails when it "holds more content than it
    shows (scroll size > client size + 1 px)".
  - The scroll size differs between engines. Chromium counts a text's font content area as
    scrollable overflow (Kanit's is 1.5 em, taller than a tight line-height); WebKit doesn't. A
    probe box of 300 px had a scroll height of 304 in Chromium and 300 in WebKit. So the spec's
    measure flags boxes in Chromium that cut nothing visible.
  - In T3 the check was changed (fixes (b) and (c) in the T3 row of
    `docs/test-infrastructure-plan.md`): a box fails only when visible content, a painted box or a
    text's line box, lies past its edge, counted after the clipping boxes inside it.
  - The spec's text was left as it is, because it changes only with the owner's approval.
- **How it was found:** T3's triage of the baseline run. The owner asked on 2026-12-18 for the
  question to be kept here.
- **How to see it:** compare the spec's H2 row with the proof cases "H2 allowed: a tight
  line-height at the box edge" and "H2 allowed: rows scrolled away in a scroll container inside a
  clipping box" in `frontend/tests/visual/audit.spec.ts`. The spec's measure fails the first in
  Chromium only and the second in both engines; the check passes both, and nothing is cut in
  either.
- **Fix idea:** with the owner's approval, reword the H2 row to: "No box with `overflow: hidden` or
  `clip` cuts visible content: a painted box or a text's line box past its edge." Its "Allowed" list
  stays. No code changes: the check already does this.
- **When fixed:** note the approval and its date in the status lines at the top of
  `docs/ui-requirements.md`, as the 2026-12-18 §3 rules are.
