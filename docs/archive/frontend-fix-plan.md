# People Party: frontend fix plan (the F phases) and the known bugs

> **Completed** (archived 2026-12-22). F0, B1, B2 and F1–F13 are done; kept for reference. Its "Open, not planned" list, with the leftovers of the plans archived before it, moved to `docs/backlog.md`; the soft warnings and real-device checks it left are in `docs/ui-suggestions.md`.

*Created 2026-12-21, after phase T4 of `docs/archive/test-infrastructure-plan.md` and the merge of its
branch to staging. It is that plan's last row, "F…": make the frontend meet the spec,
`docs/ui-requirements.md`, shared code first, then game by game. It also fixes the open bugs of
`docs/known-bugs.md`, each in the phase that touches its code.*

## How to use this document

Implement this plan **one phase at a time, each in its own fresh session**. (F1–F13 were done in one
session instead, phase by phase: owner, 2026-12-21.) At the start of a session:

1. Read this whole file, `docs/ui-requirements.md`, `docs/known-bugs.md` and the `verify-ui` skill
   (`.claude/skills/verify-ui/SKILL.md`).
2. In the status tracker below, find the next phase marked "Not started".
3. Implement only that phase.
4. Before ending the session, update that phase's row: its status, plus a short note on what was
   done, what's left, and any deviation from the plan and why.

**The rules (the test plan's rules still hold):**
- **The spec is the target.** A check is never loosened to turn a screen green, and the spec changes
  only with the owner's approval.
- **The ledger only shrinks.** A fix turns ledger entries FIXED; remove them with
  `npm run test:visual -- --prune-ledger`.
  - A NEW failure is fixed in the same phase.
  - Exception: a shared change (F1–F3) can expose a NEW failure in a game's own screen. Then the
    failure may be recorded with a note naming the game phase that fixes it.
  - F0 is the only phase that adds entries on purpose: the new H3 rule's results.
- **Bugs:** fixing a bug removes its `docs/known-bugs.md` entry and does its "When fixed" steps. A
  bug a phase finds and doesn't fix gets an entry there (`CLAUDE.md`, "Bugs you find").
- **Docs:** lines of `CLAUDE.md` or of a skill that a phase makes untrue are corrected in the same
  session.
- **Commits:** don't commit unless the owner asks.

**Every phase leaves the repo green:**
- `Tests` passes on the plain build, and on the ASan/UBSan build whenever the backend changed;
- `npm run check:minigames` passes;
- the frontend's `type-check`, `lint:check` and `format:check` pass;
- `npm run test:visual` is green against the ledger. A phase that touches shared code runs it
  unfiltered (about 18 min); a game phase may use `--game <key>`.

## Status tracker

| Phase | Work | Status | Notes |
|---|---|---|---|
| F0 | Checks and spec: H3's scroll rule made stricter (bug 9), H2's wording (bug 10); record and triage the new H3 results | Done (2026-12-21, with B1, B2, bug 3 and bug 6 in one session) | **The check:** `scanName` counts a cut-off name as `scroll` only when the innermost scroll container that cuts each of its line boxes is whole on screen and can scroll along the axis it cuts. Three proofs in `audit.spec.ts`: a list that never scrolls inside a box that cuts it (H2, H3), a bounded list that runs past the screen (H1, H3), a bounded list scrolled away, whole on screen (passes). **Spec:** H2's row and H3(c) reworded (H3(c) too, owner 2026-12-21); §7's teambased_pong exception removed. **Ledger:** one unfiltered run for all five pieces of work. 29 H3 entries (242 results) were recorded with the note their sheet's H1 or H2 entry already carries (owner 2026-12-21: same cause, same note): the host leaderboard in all 10 crowd fixtures (70, F3), right_on_time 87, memory_mixer 52, launch_party 25, crazy_counting 8. 28 marble_mania_crowd entries were re-keyed (B2's placements made `pickRecipients` pick p11-last and p14-mid instead of p15-last and p9-mid), pixel-9-edge was pruned from one of its H8 entries, and the shell_shuffle note that cited bug 4 was reworded. 1031 → 1060 entries, 7533 → 7774 results. |
| B1 | Backend bugs with no view change: rps_bracket placements (1), teambased_pong prep traffic (2), shell_shuffle round result (4), crazy_counting last submitter (7), highway_hustle lanes (8) | Done (2026-12-21, with B2, F0, bug 3 and bug 6 in one session) | Done as planned, with these deviations. **rps_bracket:** placements by knockout depth (`knockouts`, `rank_by`); `rps_bracket_crowd` has an idle bot (Tim: his round-1 match ends at its 12 s timeout, after the other half's rounds 2 and 3) and a tie (Lotte's round-1 match, replayed on the tick the round-2 matches are decided). On the old code it gave Tim 5th and a round-2 loser 9th. No extra doctest. **teambased_pong:** the prep goes out when the shown second changes, when a roster changes and to a resumed client; the worst phone at 16 players now peaks at 4 412 B/s (was 25 920); `PLAYER_PEAK_EXCEPTIONS` and spec §7's exception are gone. **crazy_counting:** `send_entities()` before `end_game()` on the timeout path too (a submit in the last tick had the same gap); `crazy_counting_basic`'s Dan now counts 3 *over* and submits, so it ends early for every seed. **highway_hustle:** `tests/late-join-test.cpp` (failed under ASan before the fix). |
| B2 | marble_mania: marbles overlap at release (5) | Done (2026-12-21) | Spawn grid of up to 4 rows × 26, filled evenly and centred (a small party keeps the six-column spacing); stacked marbles split along a golden-angle direction; the two dead `CreatePlayers` overloads deleted. `tests/marble-mania-map-test.cpp` checks 4, 16, 32 and 104 marbles at spawn and release (it failed at 16, 32 and 104 before). Both physics scenarios re-recorded on macOS arm64. |
| F1 | The app shell: heights (H9), the phone column (H7), safe areas (H8), the rotate overlay (H6), the host scale, the stylesheet race (bug 3) | Done (2026-12-21, F1–F12 in one session) | Bug 3 as noted before. Done as planned: `<main>` `h-full`, `body`/`#app` on `--vh` then `100dvh`, `--vh` set for every client, `PlayerFrame` and `RotateOverlay`, the join page in the frame, `html.host-scale`, the QR in rem. **Found in the runs:** Naive UI's `NConfigProvider` renders a wrapper div between `#app` and `<main>`; without `h-full` on it every view's box was 0 tall (every replay timed out on `data-view`). The join card's code grid had `h-full`, which pushed the name field and the Join button out of the card once a name was typed (H1, H4, H8); and its footer now has the card's width and padding (H7). Naive UI's sizes are rem in `App.vue`'s theme (`REM_SIZES`, the Card paddings): its cards kept 24 px padding and 14 px text, so a 4K host showed thin rows. **Verified** together with F2–F12 (the F13 row). |
| F2 | Names: the name policy in the backend and the join form; plain names end to end; `PlayerName` | Done (2026-12-21) | Done as planned: `util/player_name.h/.cpp` (decode once, UTF-8, trim, 1–16 code points, the rejected characters), `/join` answers 400 on a bad name, uniqueness on the plain name, `tests/player-name-test.cpp`; bots join with their plain names and `browser_path_encode` is gone; the chaos client encodes; `checkPlayerName` and its messages in the join form; the store sends the name encoded and keeps it plain; no `decodeURI` on a name anywhere; `PlayerName`. The visual suite's driver expects the join path percent-encoded (`encodeURIComponent` of the typed name). `Tests` pass on the plain and ASan builds; `chaos --game launch_party --players 4 --loops 2` passes (a first try ran a server binary built before F2; rebuilt and rerun). |
| F3 | Shared screens and building blocks: `AutoScrollList`, `MoreCount`, `useRenderedNames`, GameManager's box, the introduction, the lobby, the leaderboard | Done (2026-12-21) | Done as planned. **`AutoScrollList`:** its loop runs only while the list overflows, and the cut reads the rows in DOM order (a `v-for` ref array keeps none). A throwaway probe (8, 16 and 60 rows, 1080p and 635 px, Chromium and WebKit) reached every shown row within hold + pass; 60 rows show 18 and "+42 more" at 9.4 rem/s (cap 10). A full-height list cuts from about 19 players. **`useRenderedNames`:** a report made before the container mounts (a static canvas built from an immediate watch) is written once it mounts; marble_mania's results reported into nothing before. **The player leaderboard:** one text size smaller below 400 px, so a name keeps about 90 px at 320 px. **Check fixes (verify-ui "the check is wrong"):** H3 counted an ellipsized name only on screen and only left-to-right, so a long name scrolled out of the player leaderboard, and an Arabic name ellipsized at its left, were "hidden" (191 results). `audit.ts` now follows the box's direction in both places; three proofs in `audit.spec.ts`. The spec's H3(a) already allows an ellipsized name. |
| F4 | memory_mixer | Done (2026-12-21) | Done as planned (the owner's "+M still choosing"; the round result lists every player, the non-pickers wrong). The host grid is sized by container query units; the player cells from a `ResizeObserver` (24–72 px). From the review: the host lists' rows are small cards with their text size inside the card, so 16 players fit one pass; the highlight outlines are rem. |
| F5 | right_on_time, with its "Total" and "Not pressed" (bug 6) and FlipClock | Done (2026-12-21) | Bug 6 as noted before. Done as planned: FlipClock in `<script setup>` with `.fc-*` scoped styles in rem; one column on the play screen; results in `AutoScrollList`, the final header and rows on one grid (`4rem minmax(0, 1fr) repeat(4, 10rem)`, 10 rem rather than 9 so "Not pressed" fits); the eject button sized by container query units. Its flip clock stays a by-design ruling (18 results). |
| F6 | launch_party | Done (2026-12-21) | Done as planned: `PartyButton`'s guarded `press` (pointerdown), the lights sized by their grid cells, Launch! at the bottom of the column, results in `AutoScrollList` with small cards. |
| F7 | business_bailout | Done (2026-12-21) | The H3(b) canvas extension as planned (spec, `audit.ts`, two proofs). **Deviations:** the pan is 7 s, then a 0.6 s zoom-out, so the whole graph is on screen before a 9 s results screen ends. Labels are cut to 14 % of the width and placed at the first free spot of 12 levels above and below their point, straight over it or a label's width aside, with a leader line, or at the spot that overlaps least (the crowd's sellers of the first seconds overlapped with 5 levels). **The parser keeps its value > 0 filter:** the backend sends 0 for "didn't sell", so a sale at price 0 can't be told apart; that is `docs/known-bugs.md` entry 1 (backend). |
| F8 | rps_bracket | Done (2026-12-21) | Done as planned (also fixed the "tournement" typo). |
| F9 | shell_shuffle | Done (2026-12-21) | Done as planned. From the review: the podium is about 1.3 times bigger (it used half its area at 1080p) and its names are `text-3xl`. |
| F10 | teambased_pong | Done (2026-12-21) | Done as planned. Its round result naming only the next teams stays a by-design ruling (18 results). |
| F11 | highway_hustle and marble_mania (the canvas results) | Done (2026-12-21) | **highway_hustle:** 12 slots inside the world, names and race labels cut to fit, the hook. No "+M more": the registry caps the game at 12 players (owner, 2026-12-21). From the review: the lane marks are drawn only while racing (one crossed the 5th and 11th rows). **marble_mania:** as planned; its hook works since F3's `useRenderedNames` fix. |
| F12 | crazy_counting | Done (2026-12-21) | Done as planned; the logo left the controls (the column needs the height). Its "Submitted" list stays a by-design ruling (9 results). |
| F13 | Close-out: a full run, what's left, the report to the owner | Done (2026-12-21) | **The last run** (unfiltered, fresh fixtures, 413 tests, 7125 screenshots): green, 0 NEW, 0 FIXED, 0 STALE, 45 known. **The ledger** went from 1060 entries (7766 results) at the start of F1 to 5 entries (45 results): exactly the three by-design rulings (crazy_counting's "Submitted" 9, right_on_time's flip clock 18, teambased_pong's round result 18). **Fixed in this phase:** shell_shuffle's round-result overlay covered the timer bar, so the countdown to the next round was hidden (S5: its digit under a chip); the overlay is now inside the canvas area (`--game shell_shuffle` green, 0 warnings). **Warnings:** S1 ×70 on the join pages (the name field and the Join button were 40 px): both are 3 rem since 2026-12-22 (owner), and `--game pages` shows no warning. Left: S5 ×18 on right_on_time's flip clock (its halves, by design), and two for the owner in `docs/ui-suggestions.md` (new, 2026-12-22): rps_bracket's winner line over the dimmed bracket (S5 ×18), and teambased_pong's last round result at `tv-4k` (S7 ×2), with the checks on real devices. **Docs checked against the code:** `CLAUDE.md`, the spec, and the three skills; verify-ui's "A shared cause" now describes a ledger with no shared cause. The archived test plan's F row points here. |

B1 and B2 don't depend on the F phases. They come early because bug 1 gives wrong placements in
normal play.

---

## Decisions made with the owner (2026-12-21)

| Topic | Decision |
|---|---|
| Names on the wire | **Plain UTF-8.** The backend percent-decodes the join URL's name once, validates it (spec §2), and stores and sends the plain name. Every message carries it plain, and the frontend drops `decodeURI` on names. Spec §2's "Encoding" paragraph is rewritten in F2 to match |
| right_on_time's "Average" (bug 6) | **Total, relabelled.** The column shows the sum the ranking uses, labelled "Total" in both views. The field is renamed `total_diff`, and each round gets an explicit `missed` flag |
| H3's scroll rule (bug 9) | **Approved.** A name cut off inside a scroll container counts as reachable only when that container is the one hiding it, and it can scroll |
| H2's wording (bug 10) | **Approved.** The spec's H2 row says what the check already does |
| Host sizing | **Scale like a 1080p design.** On host pages the root font-size is `min(100vw / 120, 100vh / 67.5)`: 16 px at 1920×1080, 32 px at 4K, about 9.4 px at 1366×635. Every host size is rem (Tailwind's already are), so a host view is designed once at 1080p and fits other shapes by flex |
| teambased_pong prep (bug 2) | **Backend only.** Send the prep payload when the shown second changes, when a roster changes, and to a resumed client. No frontend change. Once the phones are under budget, the test exception and **spec §7's exception paragraph are removed (approved)** |
| Pixel goldens | **Not now.** The test plan wanted goldens of each fixed and approved screen; the owner wants to tie that to the Figma designs later. Open item, below |
| How F1–F13 run (second planning session) | **One session, phase by phase**, going on across context summaries, instead of one session per phase |
| Host lists of players | **Auto-scroll with short holds, and "+X more" past a speed limit.** A list holds about 1 s, scrolls to the bottom within about 3 s, holds about 1 s and jumps back (`AutoScrollList`). Its speed is capped at a readable 10 rem/s; when one pass at that speed can't reach every row, it shows the rows it can and a "+X more" pinned under it (`data-overflow-count`). A full-height list cuts from about 19 players, so the 16-player crowd scrolls through everyone. Replaces spec §3's "about 3 s" defaults |
| memory_mixer's "Answers locked" | **The pickers, plus "+M still choosing"** (`data-overflow-count`) during the guess; the round result lists every player, the non-pickers marked wrong. crazy_counting's "Submitted" stays a by-design ruling |
| business_bailout's result graph | **Labels only**, shortened and staggered; after the pan the graph zooms out so every label is on screen. H3(b) is extended to canvases: a `data-auto-scroll` container's `data-rendered-names` is sampled until the screen changes |
| highway_hustle's results | **No "+M more".** The registry caps the game at 12 players, and its results draw exactly the 12 slots |

## The baseline

The ledger (`frontend/tests/visual/known-issues.json`) has 1031 entries covering 7533 results.

**Shared causes, fixed by F1–F3:**

| Check | Results | Cause | Phase |
|---|---|---|---|
| H9 | 5304 | `App.vue`'s `<main>` has `h-screen min-h-screen` (100vh) | F1 |
| H6 | 624 | No rotate overlay | F1 |
| H7 | 335 | No phone column (317 in game views, 18 on the join page) | F1 |
| H8 | 267 | No safe-area padding | F1 |
| H1 | 70 | The host leaderboard with 16 players runs past the bottom | F3 |
| H1 | 60 | The host lobby is taller than a host of 731 px or less | F3 |
| H2 | about 40 | The host introduction screen is cut at the bottom (GameManager's box) | F3 |
| H1 | 3 | The join page's error message pushes the card past the smallest phones | F2 |

**Each game's own entries** (results, without the shared causes and the by-design rulings), which
set the order of F4–F12:

| Game | Own results | By design (they stay) |
|---|---|---|
| memory_mixer | about 287 | — |
| right_on_time | about 221 | 18 (the flip clock clips its digits) |
| launch_party | about 77 | — |
| business_bailout | about 50 | — |
| rps_bracket | about 44 | — |
| shell_shuffle | about 30 | — |
| teambased_pong | about 25 | 18 (the round result names only the next teams) |
| highway_hustle | 18 | — |
| marble_mania | 18 | — |
| crazy_counting | about 16 | 18 (the "Submitted" list names only who submitted) |

F0 adds H3 results to this list (expected in right_on_time, maybe launch_party, crazy_counting and
memory_mixer), and F1–F3 may move results between games.

---

## F0: checks and spec (bugs 9 and 10)

- **Spec, `docs/ui-requirements.md`:**
  - §5's H2 row becomes: "No box with `overflow: hidden` or `clip` cuts visible content: a painted
    box or a text's line box past its edge". Its "Allowed" list stays.
  - The status lines at the top note the approval of 2026-12-21.
- **The H3 check, `frontend/tests/visual/audit.ts`, `scanName`:**
  - **Today:** a name that isn't visible and whole gets the state `scroll` (reachable, H3(c)) when
    **any** clipping ancestor is a scroll container on screen.
  - **The new rule:** `scroll` only when the innermost scroll container that cuts the name's line
    box is itself whole on screen (no clip outside it and no viewport edge cuts its box), and it can
    scroll along the axis it cuts in (its scroll size is larger than its client size).
  - The H3 comments in `audit.ts` and the verify-ui skill's description of H3 say the same.
- **Proofs, `audit.spec.ts`** (both engines, `npm run test:visual -- --game audit`):
  - *fails:* a name in a scroll container with no bounded height, inside an `overflow: hidden` box
    that cuts it (right_on_time's case);
  - *passes:* a name scrolled away in a bounded scroll container that is whole on screen.
- **The baseline:**
  - run the suite unfiltered with `--record-ledger`;
  - triage every NEW H3 result with the verify-ui skill and give it a note.
  - Expected: right_on_time's host round and final results and its player final results, where
    9 to 14 of 16 rows are off screen. Other `n-scrollbar` lists with no bounded height may show up
    too: launch_party's results, crazy_counting's final results, memory_mixer's lists.
- **Done:** remove bugs 9 and 10 from `docs/known-bugs.md`, and note the check change in this row.

## B1: backend bugs with no view change (bugs 1, 2, 4, 7, 8)

Each bug's entry in `docs/known-bugs.md` has the full mechanism. The changes:

- **Bug 1, rps_bracket placements** (`rps_bracket_minigame.cpp`):
  - `matches` is heap-ordered (the final at 0, the children of `i` at `2i+1` and `2i+2`), and
    `evaluate_match()` gets a pointer into it.
  - Record each loser's knockout depth: `idx = match - matches.data()`, depth `floor(log2(idx + 1))`.
    A smaller depth means knocked out later; the champion gets -1.
  - In the forfeit branch, a removed player gets the depth of the match they left.
  - `getMinigameResult()` ranks by depth with `rank_by` (`util/ranking.h`), so losers of one round
    share a placement and byes still give 1, 2, 3, 3, 5, …
  - Drop the `minigame_result` stack and the comments that describe it (the header, and above
    `send_results`).
  - **Regression:** `scenario-test.cpp`'s coverage case allows only `<key>_basic` and
    `<key>_crowd`. So the tie goes into `rps_bracket_crowd`: one round-1 match ties once while the
    other half finishes round 2 first, and the crowd gets idle bots again. Then re-record its
    placements (`PP_SCENARIO_PRINT=1`) and drop the warning comment above `rps_bracket_crowd()`.
    A doctest case built on `tests/test-party.h` may be added as well.
- **Bug 2, teambased_pong prep traffic** (`teambased_pong_minigame.cpp`):
  - `update_round_prep_phase()` calls `send_round_prep_update()` only when the shown second,
    `ceil(remaining_round_time / 1000)`, changes.
  - `clients_changed()` resends after it removes a player from a roster.
  - A new `client_resumed()` override resends during prep. Today a phone that resumes in prep gets
    nothing until play starts: `RoundMiniGame::client_resumed` only resends in a round result.
  - Both views read `time_left` from the payload, so a once-a-second update keeps their countdown
    right.
  - Remove `"teambased_pong"` from `PLAYER_PEAK_EXCEPTIONS` in `scenario-test.cpp` (and the set, if
    it's then empty).
  - Remove spec §7's "Known exception" paragraph, and update its measured worst cases if they move.
  - Check with `PP_SCENARIO_PRINT=1 ./build/Tests -tc=Scenarios -sc=teambased_pong_crowd`.
- **Bug 4, shell_shuffle round result** (`shell_shuffle_mini_game.cpp`):
  - `send_round_result_to_host()` skips a player with `eliminated && eliminated_in_round` before
    the current round (the `RoundPlayer` fields in `round_minigame.h`).
  - The resend through `client_resumed` stays right.
  - Frame digests aren't stored, so nothing is re-recorded. Check the round-result sheets of
    `--game shell_shuffle`.
- **Bug 7, crazy_counting last submitter** (`crazycounting_mini_game.cpp`):
  - On the all-submitted path of `on_tick()`, call `send_entities()` before `end_game()`.
  - **Regression:** make every bot in `crazy_counting_basic` submit before the timer, so the basic
    scenario covers the early end, while the crowd keeps an idle player for the timeout. Re-record
    its placements if they move.
- **Bug 8, highway_hustle lanes** (`highway_hustle_map.cpp`, `create_players()`):
  - **It can happen today.** The registry's 12-player cap is checked only in `Game::next_state`,
    and joining isn't blocked during a minigame, so a 13th player can join during the 7 s intro.
  - The fix: lane `idx % 6`, one more x column per 6 players past 12, and the car type sent as
    `idx % 12` (there are 12 sprites). The cap stays 12, and the frontend doesn't change.
  - **Test:** a doctest that starts highway_hustle with 12 players and joins a 13th during the
    intro. The game ends and everyone is placed. Run it on the ASan build too.
- **Done:** the entries for bugs 1, 2, 4, 7 and 8 are removed. `Tests` passes on the plain build
  and on ASan/UBSan. The visual suite is green for the games whose frames changed (shell_shuffle,
  crazy_counting, teambased_pong, rps_bracket, highway_hustle).

## B2: marble_mania marbles overlap at release (bug 5)

- **`MarbleManiaMap::CreatePlayers`** (`marble_mania_map.cpp`):
  - There are three identical overloads; only the `vector` one is called. Keep that one.
  - Spawn on a grid that uses the drop zone's height too. Centres range over x −385…385 and
    y −280…−180, and marbles are 30 across, so the zone holds 26 columns × 4 rows (104).
  - Fill the rows evenly and centre each one, so no two marbles start on top of each other.
- **`separateMarbles_()`:** marbles with coinciding centres are split along a deterministic angle
  per index, not always sideways (1, 0).
- **Test:**
  - At 32 idle players, no two marbles are closer than 2r minus a small tolerance after release.
  - This needs a small read accessor on the map (the marbles' positions), used by a doctest case.
- **Re-record:**
  - `marble_mania_basic` and `marble_mania_crowd` are `physics` scenarios: re-record their
    placements on macOS arm64 (`PP_SCENARIO_PRINT=1`).
  - Check `--game marble_mania`.
- **Done:** bug 5's entry is removed; `Tests` passes on the plain build and on ASan/UBSan.

## F1: the app shell

The layout chain today:
- `body` and `#app` are `position: fixed; inset: 0`, with heights from `calc(var(--vh, 1vh) * 100)`
  (`assets/main.css`).
- `<main>` in `App.vue` is `relative w-screen min-h-screen h-screen`.
- `<RouterView>` is `absolute z-10 w-full h-full p-2 sm:p-4`.
- `main.ts` sets `--vh` from `innerHeight`, but only `if (isMobile())`, so on desktop the fallback
  `1vh` applies.
- App.vue doesn't know whether a page is host or player: `HostRoute.vue` and `JoinRoute.vue` pass
  `is-host` to `GameManager`.

**Changes:**
- **Heights (H9):**
  - `<main>`: `h-screen min-h-screen` → `h-full`;
  - `main.css`: `body` and `#app` take `100dvh`, with `--vh` as the fallback for older browsers;
    no bare `vh` is left;
  - `main.ts` sets `--vh` for every client;
  - memoryMixer's PlayerView root: `h-screen` → `h-full`.
  - The dev harness routes may keep `h-screen`: they aren't player pages.
- **`components/shared/PlayerFrame.vue` (new), the player page's frame (H7, H8).**
  `JoinRoute.vue` renders every state inside it: the join form, "Joined!", the player GameManager
  and the player leaderboard. The frame has:
  - a background that fills the screen and its inset bands;
  - a content column `w-full max-w-[480px] mx-auto h-full`;
  - padding `env(safe-area-inset-top/right/bottom/left)` on the column.
- **`components/shared/RotateOverlay.vue` (new), inside the frame (H6):**
  - `data-rotate-overlay`, `fixed inset-0`, above everything, with a "rotate your phone" message;
  - shown by CSS only: `@media (orientation: landscape) and (max-height: 500px)`;
  - so the desktop joiner (731 px tall and more) and the iPad never see it;
  - `main.ts`'s `screen.orientation.lock` attempt may stay: it's harmless.
- **The host scale (owner decision):**
  - `HostRoute.vue` adds a class to `<html>` on mount and removes it on unmount;
  - `main.css` gives that class `font-size: min(100vw / 120, 100vh / 67.5)`, so rem scales with
    the screen and player pages keep 16 px;
  - DOM sizes in px on host pages become rem: `PartyQrCode.vue`'s 250 px QR, and anything else
    the run shows;
  - business_bailout's `text-[2vw]` and right_on_time's FlipClock (200 px) can wait for their game
    phases;
  - Pixi worlds already letterbox to their container.
- **Bug 3, the stylesheet race** (done on 2026-12-21, see the tracker):
  - the palette becomes TS constants in `stores/colorStore.ts`, written to the `--color-*` custom
    properties in `main.ts` before the app mounts;
  - `App.vue`'s `themeOverrides` is built from the constants, not from `getComputedStyle`;
  - `main.css`'s `:root` colours can stay as the same defaults, or go;
  - then do the bug's "When fixed": `openJoinForm` in `tests/visual/driver.ts` stops moving a
    retried start's page errors into its note.
- **Verify:**
  - an unfiltered run. Expect FIXED for about 5304 H9, 624 H6, 335 H7 and 267 H8 results, then
    `--prune-ledger`.
  - The host scale shrinks everything at 1366×635 and doubles it at 4K, so look at the host sheets
    (rubric) and fix new host failures in shared code here; a game's own screen gets a note for its
    phase.
  - The S4 and S7 warnings at `tv-4k` should mostly go.
  - Ask the owner to check the safe areas (an iPhone from the Home Screen, Android with gesture
    navigation) and the rotate overlay on real phones: the test only emulates them.
- **Done:** bug 3's entry is removed (already, 2026-12-21); `CLAUDE.md`'s line on
  `calc(var(--vh, 1vh) * 100)` is updated.

## F2: names

**Today:**
- The backend reads `/join/:room/:name` with uWS `getParameter`, which doesn't decode. It checks only
  `name == ""`, compares names byte for byte (still encoded, and against the host's name "HOST"
  too), stores the encoded string and sends it in every message.
- `confettiStore.join` puts the typed name into the URL raw, and `/ ? #` break it.
- Every view runs `decodeURI`, which throws on a `%` and leaves escapes like `%26` undecoded.
- The join form checks only `length >= 2`.

**Changes, to spec §2's name policy:**
- **Backend, `src/util/player_name.h/.cpp` (new):**
  - `percent_decode(std::string_view) -> std::optional<std::string>`: none on a malformed escape
    or invalid UTF-8;
  - `validate_player_name`: trims leading and trailing spaces; counts 1–16 code points; rejects
    `/ \ ? # %`, C0 and C1 control characters, DEL, and a name of only spaces.
- **`/join` handler (`websocket.cpp`):**
  - decode, validate, then check uniqueness on the plain name among the party's players (not the
    host), then store the plain name;
  - every rejection stays an HTTP 400 on the upgrade.
- **Tests:** `tests/player-name-test.cpp` (new): the spec's cases, every crowd-roster name, the
  rejected characters, 16 vs 17 code points, emoji counted as 1.
- **Scenarios:**
  - `ScenarioDirector` creates bots with their plain names; delete `browser_path_encode` and its
    test in `scenario-test.cpp`, and simplify `plain_name()`;
  - in the visual suite, `fixtures.ts` and `driver.ts` stop decoding the recipient's name;
  - spec §2's "Encoding" paragraph says names travel plain (owner decision).
- **Chaos client, `scripts/chaos-client/chaos.mts`:** the join URL uses
  `encodeURIComponent(name)`.
- **Join form, `routes/JoinRoute.vue`:**
  - the same policy checked in code before connecting: trimmed, `[...name].length` from 1 to 16
    (code points, not `maxlength`), the rejected characters, each with an inline message (the
    "name too long" state);
  - Enter keeps joining (H10);
  - the error message fits the smallest phones (the three join-page H1 entries).
- **`stores/confettiStore.ts`:**
  - `join` sends `encodeURIComponent(trimmed)` and keeps the trimmed name as `clientName`;
  - check the Join ack's `success()` before setting `ViewState.PartyPrep`, so a rejected join can't
    show "Joined!".
- **Every name read:**
  - remove `decodeURI` from all of them: about 5 in `confettiStore`, about 25 in the minigame
    processors, 2 in the rpsBracket PlayerView;
  - names compare to `clientName` as plain strings;
  - remove the dead raw-name branches in `RightOnTimeProcessor.ts` and `UnscrambledProcessor.ts`.
- **`components/shared/PlayerName.vue` (new):** one name, `truncate min-w-0`, `dir="auto"` (the
  right-to-left roster name) and `title`. Used by F3 and the game phases for every name in the DOM.
- **Docs:** in `CLAUDE.md` (the "FlatBuffer nulls" bullet and the gotchas) and the
  create-minigame-frontend skill, "`decodeURI(x.name() || '')` every string" becomes "names arrive
  plain: `x.name() || ''`". The scenario paragraph drops "browser-encoded".
- **Verify:**
  - `Tests` on the plain build and on ASan;
  - one chaos run (`npm run chaos -- --game launch_party --players 4 --loops 2`);
  - an unfiltered visual run. Every name must render exactly as typed: the crowd roster has
    accents, emoji, CJK, RTL, an apostrophe and spaces. H10 must pass.

## F3: shared screens and building blocks

**New shared pieces** (`components/shared/`, `composables/`):
- **`AutoScrollList.vue`:**
  - its container carries `data-auto-scroll`;
  - it runs the spec §3 cycle: hold on the first rows about 3 s, scroll at a speed a row can be read
    at, hold on the last rows about 3 s, jump back to the top;
  - a list that fits doesn't move;
  - it's driven by timers or `requestAnimationFrame`, so the visual suite's fake clock runs it
    (H3(b) samples it).
- **`MoreCount.vue`:** the "+M more" element, carrying `data-overflow-count="M"`. It's for a screen
  that is up for less than one scroll cycle.
- **`composables/useRenderedNames.ts`:** a canvas that draws names on a §3 screen reports them on
  its container, as `data-rendered-names` (JSON) and `data-hidden-count` (spec §5, H3).

**Shared screens:**
- **`GameManager.vue`:**
  - the host header (`PeoplePartyHeader`) and the view box become one flex column;
  - the box is `flex-1 min-h-0` instead of `h-[97dvh]`, which today adds up to more than the
    screen;
  - keep `data-view` (a test hook).
- **The introduction:**
  - every HostView renders `introduction/Introduction.vue` in a wrapper with no height, so its
    `h-full` and `h-1/5` resolve to nothing. Give each wrapper `h-full` (one class in each of the
    10 HostViews);
  - make `Introduction.vue` fit its box at every host size;
  - `TimeComponent.vue`'s `img.size-24 -m-8` spills out of its card. It's on every player intro
    and several game screens, so size it inside the card.
- **The host lobby (`partyManagment/PartyPreperation.vue`):**
  - the left column is `justify-end`, so what doesn't fit leaves through the top. The QR is a fixed
    250 px (`PartyQrCode.vue`), and the Start button has `xl:py-12`;
  - make it fit at 1366×635;
  - the player cards go in an `AutoScrollList`, with names through `PlayerName`.
- **The leaderboard (`leaderboard/Leaderboard.vue`):**
  - *Host:*
    - the list is bounded by flex, not `height: 75vh`;
    - the podium's heights come from its box, not 40/30/20 vh;
    - the spec allows the leaderboard to scroll (S6 exempts it), but nothing may run past the screen
      (H1).
  - *Player:*
    - names through `PlayerName`, points `whitespace-nowrap`, so no "2n d." or "Point s";
    - "Vote Skip" sits in the flow below the list, not `absolute` over the 3rd row;
    - the player's own row is scrolled into view on every update, not only on mount;
    - `overflow` on the root isn't a Tailwind class: fix it.
- **Docs:** the create-minigame-frontend skill's "Layout rules" name the shared pieces and when to
  use each. `CLAUDE.md`'s frontend standards list them, and `docs/ui-requirements.md` §5's hook
  table stays as is.
- **Verify:**
  - an unfiltered run: the lobby, leaderboard and introduction entries turn FIXED, then
    `--prune-ledger`;
  - review the lobby and leaderboard sheets at every host size, 16 players included.

## F4–F12: game by game

**Each game phase:**
- fixes the game's own ledger entries (the by-design ones stay);
- adopts the shared pieces: `PlayerName`, `AutoScrollList` or `MoreCount` for host lists of
  players, `useRenderedNames` for canvases that draw names;
- makes every player screen fit 320×530 with its controls on screen (spec §4). That means no fixed
  offsets such as `mt-16` / `mt-32` / `m-16`, a flex column with `min-h-0`, and sizes from the
  column;
- reviews every screen of the game at every size with the rubric (the verify-ui skill), and
  reports what the checks can't see to the owner;
- removes the FIXED entries with `--prune-ledger`.

A `<n-scrollbar>` only scrolls when every ancestor has a definite height. Several host lists today sit
in `div.h-full > div (no height) > div.h-full > n-scrollbar` and grow without limit.

### F4: memory_mixer
- **HostView:**
  - it uses `<n-scrollbar>` without importing `NScrollbar` (Naive UI isn't registered globally), so
    both lists are unknown, inert elements. Use `AutoScrollList`, with bounded wrappers;
  - "Answers locked" lists only `submittedNames`. The players who never picked are in the payload's
    `wrong_names` but are never shown. List every player, the non-pickers marked as wrong;
  - the final ranking is bounded;
  - `GridView.vue`'s cards fit the host box.
- **PlayerView:**
  - the 5×5 grid of 60 px `vue-flip` cells with `mr-3`/`mb-3` needs about 360 px. Size the cells
    from the column width so it fits 320 px;
  - the `h-48 w-48 -mt-8` logo shrinks or goes;
  - the final ranking is bounded;
  - `overflow-ellipsis` with no `overflow-hidden` does nothing: use `PlayerName`.

### F5: right_on_time (bug 6, FlipClock)
- **FlipClock (`components/FlipClock.vue`):**
  - rewrite it in `<script setup lang="ts">` with scoped styles. Its global `.container`, `.card`,
    `.inner`, `.content`, `.back` and `.clock` classes collide with `InfoRoute.vue`'s `container`
    and vue-flip's `.back` once right_on_time has loaded;
  - the 200 px digits become rem;
  - remove the FlipClock exception from `CLAUDE.md`'s frontend standards.
  - The flip clock's half cards clipping their digits stay by design (owner, 2026-12-18), so their
    18 entries stay.
- **Bug 6** (done on 2026-12-21, see the tracker):
  - `schemes/minigamedata/RightOnTime/RightOnTimeResultPayload.fbs`: `average_diff_time` →
    `total_diff`, plus a `missed` flag per round;
  - `send_results()` fills them (`on_round_end()` already knows a missed round);
  - both views label the column "Total";
  - the host takes "Not pressed" from the flag. The final results show it today for a diff of 0,
    which is a perfect stop, while the round results use `diff == target`;
  - tied players share a rank: the host shows `i + 1` today;
  - rebuild the schemas (`npm run build:macos`) and re-run both scenarios.
- **HostView:**
  - the "disapear" typo;
  - round results and final results are bounded, in an `AutoScrollList`. Their wrappers have no
    height today, so at 16 players most rows are off screen;
  - the final results' header columns line up with the rows.
- **PlayerView:**
  - the play screen fits (about 750 px today): the `text-7xl` round, the `mt-8 mb-16` column, the
    `mt-24` target, and the `tems-center` typo;
  - the Submit button stays round on the iPad (`aspect-square`), and its text fits on narrow phones;
  - final results: names through `PlayerName`, times `nowrap` (no "0." / "1s"), and the own row
    scrolled into reach.
- **Done:** bug 6's entry is removed (already, 2026-12-21).

### F6: launch_party
- **PlayerView, the Lights screen:**
  - the wrapper starts at `mt-32`, so the Launch! button lands below the fold on short phones (H4).
    Put the button in reach at the bottom of the column;
  - the lights are `13vw` circles: size them from the column;
  - the button uses `@mousedown` on its wrapper, which skips `PartyButton`'s `disabled` guard. Use
    the button's own click;
  - the results' `mt-40`.
- **HostView:**
  - round results and final results are bounded, in an `AutoScrollList`;
  - the `justiy-items` typo.

### F7: business_bailout
- **PlayerView:**
  - `grid grid-rows-3` with a MoneyCounter card `h-3/4 my-8 p-8` taller than its row;
  - MoneyCounter's `cq` units need a `container-type` on the player side;
  - the `tems-center` typo leaves the Sell button at the top of its area;
  - the button must fit on phones and in the desktop column (the H4 at `win-laptop` and `macbook`).
- **Host results, `components/ResultGraph.vue`:**
  - the labels get `useRenderedNames`;
  - labels of players who sold at nearly the same time overlap: handle it (stagger, or truncate);
  - `text-[2vw]` → rem.

### F8: rps_bracket
- **The bracket (`RpsBracketGameView.vue`):**
  - slot names are hard-clipped: the slot is `text-nowrap overflow-hidden` with no `text-overflow`,
    and the names are child `<p>`s. Truncate on the `<p>`s;
  - `:key="row * col"` gives duplicate keys;
  - the winner overlay's `mt-auto` on a non-flex span does nothing.
- **PlayerView:** the match screen (`mt-16`, `mt-36`) and the result screen (`mt-20`, two `size-32`
  images) fit.

### F9: shell_shuffle
- **Final results (HostView):**
  - the rest list is `shrink-0 h-max overflow-y-auto`, so it never scrolls and squeezes the podium
    out of its box. Bound it, in an `AutoScrollList`, so the podium keeps its space;
  - many tied players on one podium step are bounded too.
- **Round result (`ShellShuffleGameView.vue`):**
  - the chip overlay names only the players who were wrong. With bug 4 fixed in B1, that's this
    round's;
  - spec §3 wants every player still in accounted for: list or count the survivors;
  - the ✓ branch is dead code today;
  - bound the overlay's height;
  - the chip "Dan ✗" was seen clipped at `old-laptop` (T2).

### F10: teambased_pong
- **HostView:**
  - the round-prep and round-result rosters are DOM lists, `text-2xl`, centred and unbounded, so
    they're cut at 16 players. Bound them in two `AutoScrollList`s, or make them fit;
  - the root's `m-4 … h-full` overflows by its margins;
  - the final results (`text-6xl` title, `p-4 mb-3` rows) are bounded.
- **PlayerView:** fits; the results' `text-8xl`.
- The round result naming only the next teams stays by design.

### F11: highway_hustle and marble_mania (the canvas results)
- **highway_hustle (`HighwayHustleGameView.vue`):**
  - `LEADERBOARD_LOCATIONS` has 12 slots. The 12th (y 533) is below the 480-high world, and the 6th
    draws its name above the top. Move every slot inside the world;
  - truncate the names;
  - report them with `useRenderedNames`;
  - the PlayerView (about 650 px: a big car, `mt-12 mb-12`, a 200 px joystick with a 50 px margin)
    fits.
- **marble_mania (`MarbleManiaResultsView.vue`):**
  - rows are 60 apart in an 800×600 world, so from row 10 on they fall off;
  - show all 16: rows scaled by the count, two columns, or a "+M more";
  - names run into the marble and the time label: truncate them;
  - `useRenderedNames`;
  - the PlayerView's rolling screen: the START/FINISH labels hang outside the bar.

### F12: crazy_counting
- **HostView:**
  - final results: the wrapper has no height, so the list is unbounded. Bound it, in an
    `AutoScrollList`;
  - "Submitted" overflows by its `mt-4 h-full`. Its naming only the players who submitted stays,
    by design.
- **PlayerView:**
  - the card is `w-full m-16`: 128 px wider than the column;
  - the `text-8xl` number and the `top:-25px; left:70px` result;
  - the controls fit.

## F13: close-out

- An unfiltered run. The ledger should hold only the three by-design rulings: crazy_counting's
  "Submitted", teambased_pong's next teams and right_on_time's flip clock. Anything else is listed
  with its cause for the owner.
- Report to the owner the soft warnings left, and the rubric findings the F phases reported.
- Set `docs/archive/test-infrastructure-plan.md`'s F row to Done, pointing here.
- Check `CLAUDE.md` and the skills against the code once more.

---

## Bugs → phases

| `docs/known-bugs.md` entry | Phase |
|---|---|
| rps_bracket: wrong placements when a later round finishes first | B1 |
| teambased_pong: team prep sends both rosters to every phone every tick | B1 |
| frontend: on iPhone the join form can break when the stylesheet loads late | F1 |
| shell_shuffle: the round result shows earlier eliminations as this round's losers | B1 |
| marble_mania: marbles still overlap at release from 25 players | B2 |
| right_on_time: the final results call the total "Average" and mislabel "Not pressed" | F5 |
| crazy_counting: the host never shows the last submitter | B1 |
| highway_hustle: start lane read out of bounds above 12 players | B1 |
| visual suite: H3 counts a cut-off name as reachable inside a scroll container that can't scroll | F0 |
| visual suite: the spec's H2 wording doesn't match its check | F0 |

All ten were fixed on 2026-12-21, in one session (the B1, B2 and F0 rows, and the F1 and F5 notes).

## Open, not planned

Moved to `docs/backlog.md` when this plan was archived (2026-12-22).

## Critical files

- **New:**
  - `frontend/src/components/shared/` — `PlayerFrame.vue`, `RotateOverlay.vue`, `PlayerName.vue`,
    `AutoScrollList.vue`, `MoreCount.vue`;
  - `frontend/src/composables/useRenderedNames.ts`;
  - `backend/src/util/player_name.h/.cpp`;
  - `backend/tests/player-name-test.cpp`.
- **Shared:**
  - `frontend/src/App.vue`, `main.ts`, `assets/main.css`, `stores/colorStore.ts`,
    `stores/confettiStore.ts`;
  - `routes/JoinRoute.vue`, `routes/HostRoute.vue`;
  - `components/GameManager.vue`, `introduction/Introduction.vue`, `TimeComponent.vue`;
  - `partyManagment/PartyPreperation.vue`, `PartyQrCode.vue`;
  - `leaderboard/Leaderboard.vue`;
  - `backend/src/websocket.cpp`, `backend/src/dev/scenario.cpp`, `scenario_director.cpp`;
  - `scripts/chaos-client/chaos.mts`.
- **Tests:**
  - `frontend/tests/visual/audit.ts`, `audit.spec.ts`, `driver.ts`, `fixtures.ts`;
  - `known-issues.json` (only through `--record-ledger` / `--prune-ledger` and triage notes);
  - `backend/tests/scenario-test.cpp`.
- **Per game:** `frontend/src/components/<game>/`, and for B1, B2 and F5,
  `backend/src/minigames/<game>/`.
