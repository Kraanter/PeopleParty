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
  (`frontend/tests/visual/known-issues.json`, from T3).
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

## 3. marble_mania: marbles still overlap at release from 25 players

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

## 4. highway_hustle: start lane read out of bounds above 12 players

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
