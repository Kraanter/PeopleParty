# People Party — Test Infrastructure Plan

> **Completed** (archived 2026-12-21). T0–T4 are done; kept for reference. Its last row, the F phases, continued in `docs/archive/frontend-fix-plan.md` (done 2026-12-21); the deferred pixel goldens are in `docs/backlog.md`.

*Created: 2026-12-14, in a planning session after Phase 5 of `docs/archive/backend-infrastructure-plan.md`.
It covers an audit of the test infrastructure, many-player scenarios, and visual tests of the
frontend on real device sizes. The UI rules the tests check live in their own spec,
**`docs/ui-requirements.md`**.*

## How to use this document

Implement this plan **one phase at a time, each in its own fresh session**. At the start of a
session:

1. Read this whole file and `docs/ui-requirements.md`.
2. In the status tracker below, find the next phase marked "Not started".
3. Implement only that phase.
4. Before ending the session, update that phase's row: its status, plus a short note on what was
   done, what's left, and any deviation from the plan and why.

**The rule this plan exists for: the tests are written right first, from the spec, and the frontend
is fixed afterwards.**
- A test is never bent to match a view that breaks the spec.
- A failing hard check is either fixed in the frontend or listed in the known-issues ledger.
- A check changes only when it's wrong, meaning it flags a screen that meets the spec. The reason
  goes in the phase's row.
- The spec changes only with the owner's approval.
- **T0–T4 change no frontend code,** apart from the one `data-view` test hook in T2.

**Every phase leaves the repo green:**
- `Tests` passes on the plain and ASan/UBSan builds;
- `npm run check:minigames` passes;
- the frontend's `type-check`, `lint:check` and `format:check` pass;
- from T3 on, `npm run test:visual` is green against the ledger.

Lines of `CLAUDE.md` a phase makes untrue are corrected in the same session. Don't commit unless the
owner asks.

## Status tracker

| Phase | Work | Status | Notes |
|---|---|---|---|
| T0 | `docs/ui-requirements.md` (the spec: devices, party sizes and names, screens, layout per context, checks, test hooks, review rubric) and this plan | Done (2026-12-14) | Written and reviewed by the owner the same day. The answers to the five review points are under "Decisions made with the owner" (the last five rows), and the spec's "To confirm" section is removed. **Deviations from the approved plan:** (1) the device sizes are pinned from the subtraction table in the spec §1, so the old laptop is 1366×635 (the plan said ≈650) and the Samsung landscape is 732×280; (2) the iPad uses the Mac user agent real iPadOS Safari sends, under which `isMobile()` treats it as a desktop (corrected in T2: its iPadOS fallback counts it as mobile); (3) the spec ends with five "To confirm in review" points, each with a proposed default; (4) added after an owner question about buttons behind the system bars: the `edge` (Android gesture bar) and `app` (iPhone Home Screen) modes in spec §1, emulated through Chromium's `Emulation.setSafeAreaInsetsOverride`; H8 (safe area), H9 (no `vh`/`lvh` heights: a test viewport has no browser bars, so a `100vh` layout looks fine there but sits behind the bars on a phone) and H10 (Enter joins). |
| T1 | Backend: the frame recorder and `PP_SCENARIO_RECORD`; the coverage cases skip `local_only` games; 10 crowd scenarios (finished games only); the stress column; playability stats; the `/join` room-length fix with a test; a backend CI job | Done (2026-12-15) | Built to the plan, with the owner's decisions of 2026-12-15: a game failing at 32 gets a small fix or a bug note (now an entry in `docs/known-bugs.md`); budgets per role; CI runs the plain Debug `Tests` only. All 52 cases pass on the plain build (about 9 s) and on ASan/UBSan. `PP_SCENARIO_RECORD` writes 21 fixtures (11 basic + 10 crowd), checked with a throwaway script that decodes every frame with the generated `frontend/src/flatbuffers`. **What was added:**<br>• `parse_room_code` (`websocket.cpp`, used by `/join` and `/resume`, tested in `tests/room-code-test.cpp`)<br>• `browser_path_encode`, `crowd_roster()` and `crowd_players(n)` (`src/dev/scenario.cpp`)<br>• `FrameRecorder`<br>• `Game::last_result()`<br>• `check_everyone_placed` in the idle and removed-player runs, at 4 and at 32 players<br>• spec §7 "Playability budgets", approved by the owner. Per role, the largest frame and the peak bytes in any 1 s window: host 8000 B and 48000 B/s, player 2000 B and 8000 B/s. The slowest tick must stay under its state's own tick interval; this is not asserted on sanitizer builds (`PP_SANITIZED`, set by `PP_SANITIZER`)<br>• `.github/workflows/backend-tests.yml`<br>**Deviations from the plan:**<br>(1) `ScenarioDirector` got a `start()`. `Game::attach_scenario` calls it after storing the director, so the host's first lobby frames and the bots' joins are recorded.<br>(2) `Scenario::players` hold the plain typed names. The director stores each bot's name encoded and reports placements in the plain names, so the expected placements read like the spec.<br>(3) `Game::last_result()` exists because `getMinigameResult()` can only be read once (RPS pops its stack).<br>(4) `run_scenario` keeps going 3 s past the first leaderboard frame, to capture podium frames.<br>(5) The coverage case requires both `_basic` and `_crowd`. It also checks the name suffix and that a crowd's players are `crowd_players(min(16, max))`.<br>(6) Fixtures intern the screen keys: a `screens` array, with each frame stored as `[t, screen, base64]`. This keeps the Pong crowd fixture small.<br>(7) The peak bytes per second leaves out lobby frames (state PartyPrep); otherwise the join burst at t=0 dominated every peak.<br>(8) The shell_shuffle `guess_at` helper wasn't needed: a guess at +10000 into each round falls inside the guess window for every seed.<br>(9) rps_bracket got a public `current_opponent()` for its crowd script (lower roster index wins, so no tie whatever the draw), and its crowd has no idle bots (bug 1).<br>(10) `MiniGame::round_stage_name()` exposes the round stage for the screen key; `stage_name()` moved to `minigame.h`.<br>(11) The tick check times the tick in thread CPU time, not wall time. Timed by the wall clock it was flaky: with every core loaded, a tick of under 1 ms measured 40–90 ms (preemption), and the check failed in three games. In CPU time the worst tick under the same load is 1.5 ms. The rule (under the state's interval) is unchanged; the spec §7 sentence on how it's measured now says CPU time (the owner approved it on 2026-12-15).<br>**Bugs found:** one fixed. From round 4, memory_mixer's `set_round_difficulty` divided by an integer 0 and stored infinity in an `int`, which is UB. UBSan caught it on the crowd game; the fix skips the division and changes no behaviour. Four are open, each described in **`docs/known-bugs.md`**:<br>• rps_bracket placements go wrong when a later round finishes first. The crowd script avoids it.<br>• teambased_pong's team prep sends 25 920 B/s to each phone at 16 players. It's a per-game exception in `PLAYER_PEAK_EXCEPTIONS` and in spec §7.<br>• marble_mania marbles still overlap at release from 25 idle players.<br>• highway_hustle reads a start lane out of bounds above 12 players; only the registry's cap prevents it.<br>**Stress:** all 9 eligible games pass ×32, idle and removed-player, with no backend change needed, so the backend skill gets no stress note. **CI:** the `act` dry run failed before the workflow started: GNU tar inside Docker's amd64 emulation on Apple silicon hits "Function not implemented". So the workflow's own commands ran by hand in the same image, `catthehacker/ubuntu:act-latest` (amd64, GCC 15.2, cmake and g++ added by apt because the image lacks them). The steps were a clean Conan install, `npm run build`, building `Tests` and running it. All 52 cases pass, with no compiler warnings. Every non-physics scenario, business_bailout's `double` path included, keeps its placements on x86-64, so no scenario was marked `physics`. GitHub's `ubuntu-latest` defaults to GCC 13, which this run didn't test; the code uses no C++23 feature newer than GCC 13. **First real run (2026-12-21):** the workflow passed on the owner's pull request (GitHub's `ubuntu-latest`), and the branch was merged to staging. |
| T2 | The Playwright replay harness: setup, WebSocket routing, the fake clock, stubs, the `data-view` hook, checkpoints, screenshots, gallery and contact sheets, static pages, `--headed --realtime` | Done (2026-12-16) | Built to the plan, with the owner's decisions of 2026-12-15 (fonts disk cache, pinned room code, iPad counts as mobile, middle placement as the third crowd recipient). `npm run test:visual` in `frontend/` records the fixtures, replays them through the production build in 7 projects (`host`, `iphone`, `ipad`, `android`, `desktop-player`, `edge`, `app`), and writes the shots, contact sheets, `gallery.html`, `report.md` and `shots.sha1` to `frontend/test-results/visual/`. The only app change is `data-view` on `GameManager.vue`. **Full run** (every finished game, 10 cores, 5 workers): 291 tests (260 replays and 31 static pages), all passing, with 0 harness failures and 0 page errors. It made 6271 screenshots and 399 contact sheets (about 0.9 GB) in **36 min**. The long pole is the host replays of the four continuously drawn Pixi games (business_bailout, crazy_counting, highway_hustle, marble_mania), at 8–12 min each, about a ninth of real speed. That isn't profiled; a speed-up could draw fewer fake animation frames between checkpoints. **Determinism:** three runs of shell_shuffle on the same fixtures. 737–739 of the 752 screenshots are byte-identical; the rest differ only by raster noise, with layout, text and positions identical. The noise is WebKit resampling color emoji (the leaderboard's 🔥 names), plus faint compositing differences of at most 14/765 near the intro timer and the host lobby list. T3's DOM checks don't see it; pixel goldens will need a small threshold. **Realtime:** `--headed --realtime --game shell_shuffle --role player:Ann` plays at 1× (57 s for a 52 s fixture); the view mounted, with 0 page errors. **Join-form flake:** in WebKit under the paused clock, the join form's start failed about 1 run in 60, never on a real clock. Either the name field didn't appear, or the browser's autofocus took the typed name. (T3 traced the first to an app bug, WebKit running the app before a late stylesheet applies: `docs/known-bugs.md`, "frontend: on iPhone the join form can break when the stylesheet loads late".) `openJoinForm` retries with a fresh navigation, up to 3 times, with a note in the record. After the fix, 100 stress runs on iphone and ipad all passed. <br>**Deviations from the plan:**<br>(1) The driver decodes no FlatBuffers: the fixture's `screens` names give the screen keys.<br>(2) The driver injects heartbeats: an empty frame 5 s after the last frame sent, as the server does. The recorder skips empty frames, and the app's watchdog resumes after 12 s of page-clock silence.<br>(3) The room code is pinned with `pp::seed(scenario.seed)` at the top of `run_scenario`, so every fixture's party is 8305.<br>(4) A `run.ts` wrapper, run by `tsx`, because Playwright's CLI rejects custom flags and the fixtures must exist before test collection. It passes `PP_VISUAL_*` variables. It adds `--device` for realtime (default `macbook` for the host, `iphone-15` for a player).<br>(5) **Screen keys**, now in spec §3 (owner approved, 2026-12-17):<br>• the lobby is `<role>/lobby`; PartyPrep subtypes are data, not screens;<br>• the leaderboard is `<role>/leaderboard/<sub>`;<br>• a key gets `/round-result` when its payload type is sent in both the PLAYING and the ROUND_RESULT round stage. shell_shuffle's player otherwise had its round-1 checkpoint show "Correct!" instead of the cups.<br>A screen is keyed by the type of the last message, so a data-only message that follows in the same instant carries the label. memory_mixer's phones get `PlayerSubmitted` right after `RoundResult`; their round result is captured under `…PlayerSubmitted/r<n>/round-result`, and the report lists `MemoryMixerRoundResult` as having no checkpoint of its own.<br>(6) **Checkpoint timing:**<br>• after the last frame of a key's last run that a positive gap follows, at `t + min(gap, 1000)`;<br>• the final screen at `+2000`;<br>• the sweep pauses the replay: its fake time is added to an offset, instead of the plan's sweep budget;<br>• the lobby is always checkpointed, because a scenario's lobby frames all come at t = 0.<br>(7) The mount barrier is the **2nd** MiniGame frame + 500 ms. GameManager's `watch(data)` isn't immediate, so the 1st frame only mounts GameManager.<br>(8) WebKit reports `navigator.maxTouchPoints` 0, so an init script sets 5 in the iphone and ipad contexts.<br>(9) `goto` waits for the route's component (routes are lazy chunks) and then 150 ms of real time for the browser's autofocus, before any clock advance.<br>(10) `format`/`format:check` widened to `tests/` and `playwright.config.ts`; a `tsconfig.visual.json` project type-checks them (Node and DOM libs).<br>(11) Realtime mode writes no record. It checks the mount and prints the page errors.<br>(12) `join-wrong-code` and `join-name-taken` are the same flow at the socket: the backend answers both with HTTP 400 on the upgrade, so the two pages show the same screen.<br>**For the T3 baseline** (seen in the sheets; not fixed, since T2 changes no app code):<br>• the host lobby's player list is clipped at laptop sizes;<br>• at `tv-4k` everything is tiny;<br>• shell_shuffle's round-result chip "Dan ✗" is clipped at `old-laptop`;<br>• on narrow phones the player leaderboard breaks words ("2n d.", "Point s"), and "Vote Skip" covers the 3rd row;<br>• a playing screen's checkpoint often comes after the bot's input, so the input controls may not be on screen there (an H4 question).<br>No backend bug found. **Left:** a commit (the owner's). |
| T3 | The audit checks (spec §5), the known-issues ledger, the baseline run and its triage | Done (2026-12-18) | Built to the plan, with the owner's decisions of 2026-12-18 (a before-input checkpoint for the controls; H3 on elimination round screens in round 1 only; the generalised `/round-result` split, which changes only launch_party's `LaunchPartyResult` keys, checked on all 21 fixtures). `npm run test:visual` now audits every screenshot with the §5 checks (`tests/visual/audit.ts`, run in the page after each shot; the clock-driven parts in `checks.ts`) and judges the hard failures against the ledger `tests/visual/known-issues.json` (`ledger.ts`): red on a NEW failure, a FIXED one or a STALE entry. `--record-ledger` adds the NEW failures ("untriaged"), `--prune-ledger` removes FIXED and STALE ones. The report and the contact sheets show each result's outcome and offenders; `report.md` adds "Failures by cause" (check and offender signature, with counts across games: the input for the F plan's "global first" list), the backlog by game and the warnings by game. **Proofs:** `audit.spec.ts` (`--game audit`, the `audit-chromium` and `audit-webkit` projects) proves every hard check on broken markup and every allowed pattern on clean markup: 50 cases, 100 tests, green in both engines. **The ledger proof:** with one entry deleted, a filtered run went red with exactly its three results as NEW; restored after. **Baseline:** the first full run recorded 1067 entries (7958 screen × device results; 19 min 50 s, the audits 90 s summed over the workers). Triage fixed eight check faults (below) and left 1031 entries, 7533 results, each with a note. By check: H9 5304 (`App.vue`'s `h-screen min-h-screen` on every player page), H2 682, H6 624 (no rotate overlay yet), H7 335, H8 267, H3 166, H1 133, H4 22; no H5 or H10. By game: memory_mixer 1163, teambased_pong 1018, launch_party 988, right_on_time 941, shell_shuffle 748, business_bailout 545, highway_hustle 532, crazy_counting 531, marble_mania 509, rps_bracket 423, the static pages 135. **Full run:** 16 min 22 s on 10 cores: 397 tests (260 replays, 37 static pages, the 100 proofs), 7125 screenshots on 445 contact sheets; the audits add 75 s summed over the workers. Green against the ledger, with 661 soft-check warnings for the reviewer.<br>**Deviations from the plan:**<br>(1) H8–H10 are included: T0 added them to the spec after this plan said H1–H7.<br>(2) A ledger entry is `{fixture, recipient, screen, check, devices[], note}`, one per contact sheet and check: `recipient` (the job label: `host`, `p0`, `p0-longest`, `p15-last`, `p8-mid`, or a page) instead of `role`, since a crowd fixture has three player recipients and the screen key already holds the role; `devices[]` instead of one `device`, or thousands of near-duplicate entries.<br>(3) A fourth outcome, **STALE**: an entry no unfiltered run audits (a renamed screen, or a check that no longer applies there). A filtered run (`--game`, `--fixture`, `--role`, `--fixtures`) judges only the entries in its scope.<br>(4) H4 also applies to the tablet and the desktop joiner: the spec's "portrait" is set against the landscape-overlay case.<br>(5) A clip box the size of the viewport counts as the viewport (`body` and `#app` are `position: fixed; inset: 0; overflow: hidden`): content past it is H1, content clipped in a smaller box is H2, never both.<br>(6) A "visible element" in H1 and H2 is one that paints (a background, border, shadow, image, canvas or control) or text, so an empty wrapper is never an offender.<br>(7) H2 skips a `data-auto-scroll` list: it clips by design and H3(b) checks it brings every name on screen.<br>(8) H5 errors are attributed to the screen and device they happened at (before the first screen frame: the lobby).<br>(9) `--game audit` runs the proofs alone, without recording fixtures.<br>(10) Smooth scrolls land at once (an init script on the fake clock, `instantScrollScript` in `stubs.ts`). They run on real time, so the leaderboard's scroll to the player's own row stood wherever the machine's load left it, and its H8 results at the edge phones moved between full runs. Like a CSS animation in `settle()`, the scroll is fast-forwarded to where it ends.<br>(11) A join-form start that the harness retries keeps its page errors in its note, not in H5. They come from a listed bug (the WebKit stylesheet race, below) that hits about one WebKit start in 60 to 90, so H5 would flip between runs; the comment above `openJoinForm` points at the entry.<br>**Check fixes from the triage** (each a check that flagged a screen meeting the spec; each with a case in `audit.spec.ts` that fails without the fix):<br>(a) **Text is judged by its line box.** A text range's rect is the font's content area: Kanit's is 1.5 em, taller than a tight line-height such as Tailwind's `text-5xl` (1). It flagged whole, visible names in a `truncate` box as cut (H3, the shell_shuffle podium), the round timer as clipped (H2) and stacked lines as overlapping (S5).<br>(b) **H2 needs visible content past the edge.** The scroll size alone over-reports in Chromium, which counts a text's content area as scrollable overflow (WebKit doesn't: a probe box of 300 px had a scroll height of 304 in Chromium and 300 in WebKit). A box now fails only when a painted box or a text's line box lies past its edge.<br>(c) **H2 counts only what reaches the box's edge** after the boxes that clip first, inside it. The player leaderboard's NScrollbar root overflows by 3–5 px for a moment after mounting, and the rows scrolled away inside its own scroll container were counted as hidden by the root. That also made the result timing-dependent: the failing device moved from win-laptop to macbook between two full runs.<br>(d) **H9 flags only the element whose own declaration uses vh or lvh.** An `h-full` child of a vh box, or an auto-height `html` around it, moved with it and was reported too.<br>(e) **A face turned away isn't shown** (`backface-visibility: hidden` under a `rotateY(180deg)`): `checkVisibility` doesn't see it. memory_mixer's vue-flip cells had their back-face buttons reported as covered (H4) while the front faced the player.<br>(f) **H4: a control with `pointer-events: none` is reachable when the tap lands on its own ancestor** (not `body`): right_on_time's and business_bailout's eject button only draws, its `eject-button-hit-area` wrapper owns the tap. A plain wrapper without a listener passes too; the DOM can't tell them apart.<br>(g) **H7 and S7 count CSS background images, by the area they draw** (`background-size`, `-position`, `-repeat`; the natural sizes are loaded before the audit): the spec says "image", and memory_mixer's icons and the PeoplePartyLogo are drawn that way. Found when (e) took away the back-face buttons that had stood in for the icons. A background as big as half the screen is a backdrop, not content.<br>(h) **H7 and S7 count every control box, a disabled one too:** they had borrowed H4's list of enabled controls, so memory_mixer's taken cells counted only by their "?", and the grid looked 16 px off the centre.<br>**Limits the checks keep:** glyph ink past the line box (a descender under a line-height of 1) isn't seen; H9 misses a vh length behind a custom property (`height: var(--h)`); the ledger knows that a check fails on a screen at a device, not why, so a second cause on an already failing screen stays known until the first is fixed (the report's offenders show it).<br>**Questions for the owner, answered on 2026-12-18:**<br>• **H2's wording:** "scroll size > client size + 1 px" is engine-dependent (fix (b)). Proposed: "No box with `overflow: hidden` or `clip` cuts visible content: a painted box or a text's line box past its edge". Still open: kept in `docs/known-bugs.md` as "visual suite: the spec's H2 wording doesn't match its check".<br>• **By design, no change:** crazy_counting's `CrazyCountingHostEntities` (the "Submitted" list names only the players who submitted), teambased_pong's `TeambasedPongRoundResult` (only the next round's teams, not the players knocked out this round) and right_on_time's flip clock (each half card clips its digit, a split-flap). Neither the spec nor the checks change, so their ledger entries stay, with notes saying they are by design and not a frontend fix. right_on_time_basic's note also names the real cut found on the same screens at four devices.<br>**Bugs found:** three in **`docs/known-bugs.md`**: on iPhone the join form can break when the stylesheet loads late (WebKit runs the app's module script before a pending stylesheet applies, so `App.vue`'s Naive UI theme gets empty colours and the name field throws when it renders; seen as an H5 on one retried start, confirmed in Playwright WebKit with the stylesheet 300 ms late); shell_shuffle's round result shows earlier eliminations as this round's losers; crazy_counting's host never shows the last submitter. Two in ledger notes, as visual checks catch them: memory_mixer's HostView uses `<n-scrollbar>` without importing `NScrollbar` (an unknown element, so its lists don't scroll: H3), and its "Answers locked" list leaves out the players who never picked (H3). **Repo:** no app code changed (`git diff --stat frontend/src` is empty); the backend change is the dev-only recorder (each bot's input times, for `/before-input`); `Tests` pass on the plain and ASan/UBSan builds. |
| T4 | The `verify-ui` skill, updates to the three minigame skills, `CLAUDE.md`, and a fresh-agent dry run | Done (2026-12-18) | Built to the plan, with the owner's decisions of 2026-12-18 (below). **What was added:**<br>• `.claude/skills/verify-ui/SKILL.md`: the rules; running (which `--game` for which change, timings, what red means); `report.md` section by section; reading a contact sheet; the replay records and a query for every failure; querying and editing the ledger through `loadLedger`/`writeLedger` (an unchanged ledger round-trips byte for byte); the triage cases (breaks the spec, shared cause, check fault, check misses a failure, spec doubt, behaviour bug, harness problem, FIXED and STALE); the rubric; done criteria; the final report<br>• `create-minigame-backend` in two parts: Part 1 builds a `local_only` game with no scenario or row (a smoke-test row may be added locally and removed); Part 2, "Finish the game", only on the owner's word: remove `local_only`, `_basic`, `_crowd` (roster, spread placements for the visual recipients, §7 budgets), the row with `players_stress`, the §3 and `H3_SCREENS` rows, plain and ASan `Tests`, then `verify-ui`<br>• `create-minigame-frontend`: a "Layout rules" section from spec §1–§5 (sizes, host box and lists, text scaling, no `vh`, `truncate` names, canvas name hooks, what's F-global), the build-step verify, and a "Finishing" section<br>• `CLAUDE.md`: step 4 "Finishing" in "Adding a new minigame", the visual-failure bullet of "Bugs you find", `verify-ui` in the Testing paragraph, a Skills line in Key File Locations<br>• `report.md`: an "Untriaged ledger entries" section (`sheets.ts`)<br>**Decisions made with the owner (2026-12-18):** (1) **shared causes**: until F-global, every fixture fails on shared code (H9 App.vue `h-screen`, H6, H7, H8, the lobby's and the leaderboard's H1), 450–930 results per game; a newly finished game's own views must pass, and its shared-cause failures get entries with the note the other games carry, after checking their offenders. "Never for a new game" became "never for a new game's own screens" in this plan's T4 section, `CLAUDE.md`, `ledger.ts`'s about text (and the ledger's) and `run.ts`'s help. (2) The dry run triages right_on_time.<br>**Deviations from the plan:**<br>(1) The report section is test code the plan didn't list; triaging untriaged entries needs their offenders and sheets, which the report only counted.<br>(2) The `CLAUDE.md` Testing section already had the visual suite, the recorder and the backend CI job (T1–T3); T4 added the `verify-ui` pointers.<br>(3) Both minigame skills also had stale guidance, corrected here: the frontend skill told views to use `h-screen` (H9) and sized phones at 320–430 px; the backend skill had no crowd scenario, no `players_stress`, no plain-vs-encoded names, and wrote the tests while building.<br>(4) `create-minigame-schemas`: no change, as expected.<br>**Dry run:** a backup of the ledger, then the 133 right_on_time entries set to "untriaged"; a fresh agent got only "use the verify-ui skill to triage them" (not the ledger's git history, not the backup). It ran the suite, read the sheets and records, and wrote notes. Compared entry by entry: **117 notes identical; the other 16 have the same classification and cause in more precise words** (the flip-clock entries name the first cut element; the player RightOnTime entries say the centred view is cut at the top and the bottom). It found the owner's flip-clock ruling in the T3 row, used the shared notes word for word, and added, removed or re-device'd nothing. **Caveat: the comparison is partly contaminated.** The setup left the baseline run's `report.md` on disk, whose "Known issues by game" showed the old notes, and the agent read it before its own run. The shared notes and the reused game notes exist in other games' entries too, but the identical wording can't count as independent proof. The owner decided against a clean re-run (2026-12-18); it would have cost about the same again (the agent used 261k tokens, 9.5 min). A future dry run deletes `frontend/test-results/visual/` first. **The skill gaps it reported, all fixed in the skill:** run before reading a report (a stale one misleads); the records and a query (the report caps lists); accuracy over uniform wording when a shared cause plays out differently; a case for a check that misses a failure; shared causes apply to re-triaged entries of existing games too; where the owner's rulings live once the notes are gone. The ledger was then restored from the backup (`cmp` identical) and right_on_time is green against it.<br>**Bugs found by the dry run** (checked against the code and the sheets), in **`docs/known-bugs.md`**: right_on_time's final results label the total "Average" and show "Not pressed" only for a 0 ms diff (a missed round shows its target); and **visual suite: H3 counts a cut-off name as reachable inside a scroll container that can't scroll** (`scanName`: any on-screen scroll container among the clips makes it `scroll`). right_on_time's 16-row results show 2–7 rows below 4K with only H2 marked. A fix makes a check stricter, so it waits for the owner.<br>**Rubric findings from the dry run** (for the owner, not the ledger): on the player's final results and the shared player leaderboard, long names break mid-word and times wrap ("0." / "1s"); at 16 players the player's own result row is off screen and can't be scrolled to; the Submit button is an ellipse on the ipad and its text overflows on several phones; host round results show 2–7 of 16 rows below 4K and are a tiny island at `tv-4k`; a typo "disapear" on the host; `FlipClock.vue` uses the Options API and global `.container`/`.card` styles, against `CLAUDE.md`.<br>**Checks:** frontend `type-check`, `lint:check`, `format:check`; `npm run check:minigames`; `./build/Tests` 52/52 on the plain build. No backend change, so the ASan run and a full unfiltered visual run were skipped (no app code and no check changed). **Left:** a commit (the owner's). |
| F… | The frontend fixes, in a separate plan written after the T3 baseline: global first, then game by game | Done (2026-12-21) | **Done in `docs/archive/frontend-fix-plan.md`** (every phase, F0–F13, on 2026-12-21; the ledger holds only the three by-design rulings), which has its own status tracker: F0 (checks), B1–B2 (backend bugs), F1–F3 (shared), F4–F12 (game by game), F13 (close-out). It also schedules every entry of `docs/known-bugs.md`. The rubric findings of the T2 and T4 rows are assigned to its phases. The owner's decisions of 2026-12-21 are recorded there: plain names on the wire, right_on_time's "Total", the H3 and H2 check edits, the 1080p host scale, teambased_pong's prep fix, and pixel goldens deferred. This plan was archived when its own phases were done, so the F phases are tracked only there. |

---

## Context

Upcoming minigames and features will mostly be built with Claude Code, so **verification has to be
something Claude can run and judge, not the owner.**

The backend is well covered:
- 49 doctest cases in about 2 s;
- deterministic scenarios, one per game;
- sanitizer builds and the chaos client.

The frontend has **no automated tests at all**, and nobody checks how a screen *looks*:
- whether it fits a phone;
- whether 16 players overflow a list;
- whether long names break rows;
- whether a 4K TV renders it tiny.

The owner asked for three things:
- an audit of the test infrastructure;
- scenarios with many players, for playability and above all for the frontend views. Lists must deal
  with overflow on purpose: "+2 more players…" or another solution, as long as it's thought about.
  The leaderboard's scroll is fine;
- visual tests across phone and host resolutions, including a player joining from a computer.

### Decisions made with the owner (2026-12-14)

| Topic | Decision |
|---|---|
| Party size | **16 players** must look good everywhere. **32** must still *work* in every game without a lower cap (functional checks only). HighwayHustle stays capped at 12 |
| Desktop joiner | Player views render in a centred **phone-width column** (at most 480 px) on wide screens |
| Names | **At most 16 characters**, enforced in the join form and the backend. Unsafe URL characters are rejected, and names are encoded properly |
| Landscape phones | A full-screen **"rotate your phone"** overlay. Full layouts are required in portrait only |
| Devices | **Real devices**, not round numbers: older and newer iPhones and Samsungs, a Pixel, an iPad, real laptops and TVs. Each is measured as the area its browser shows with its bars visible (the spec §1) |
| Order of work | The tests first, from the spec. A large failing baseline is expected and kept in a ledger. The frontend fixes come after |
| Host lists (spec review) | A host list of players in a scroll container that doesn't move by itself is a **warning**, not a failure. The preferred fix for a long host list is **auto-scroll**: hold on the first rows, scroll slowly to the bottom, hold on the last rows for a few seconds, jump back to the top, repeat (spec §3) |
| Name length (spec review) | Counted in **code points**: one emoji is one character |
| Unfinished games (spec review) | **Never tested.** A game's tests are written once it's finished, meaning its registry entry no longer has `local_only`. Tests written while the owner is still steering a game would keep changing. Unscrambled is out of the visual suite |
| MacBook (spec review) | Keep the Dock-visible window (1470×765), and add a fullscreen MacBook (≈1470×919, 16:10, a shape no other host has) |
| Edge-to-edge (spec review) | Test **both** modes, `edge` and `app`: "best to be prepared for anything" |

## Audit: what exists, what's lacking

**Strong, kept as is:**
- **Backend `Tests`:**
  - 49 cases in about 2 s;
  - `RoundMiniGame` and stage-machine tests;
  - idle and removed-player runs of every game through a coverage-checked table
    (`tests/minigame-test-cases.h`);
  - `any_seed` scenarios replayed under 5 other seeds.
- **Scenarios:** deterministic, round-anchored, and checked against their replay by frame digest.
- **Sanitizer sweeps and the chaos client:** races, crashes and reconnects.
- **`check:minigames` in CI.**

| Gap | Effect |
|---|---|
| **The backend `Tests` run nowhere in CI** (`.github/workflows/` has only the frontend checks and the deploys) | A Claude-made change can break the backend and still merge |
| **Every scenario and test uses 4 players** | No check that a game plays, ranks or performs with 16–32 players. Known risks: MarbleMania's spawn row (marbles overlap from about 26 players), Pong's roster frames every 33 ms, a 32-player RPS bracket |
| **No frame recording**: the digest is only compared with its own replay and never stored. `PP_SCENARIO_RECORD` and the phone mirror were deferred in Phase 2c and never built | The frontend can't be driven by real game data without a live backend and real phones |
| **No frontend tests**: no Playwright, vitest or browser in `frontend/`. The dev harnesses cover 4 HostViews and shellShuffle's GameView with hand-made objects: no FlatBuffer decoding, no PlayerViews, no `GameManager` | Layout breakage is found by eye, by the owner |
| **No name policy**: no maximum length, the name goes raw into the join URL (`confettiStore.ts` `join`), and `decodeURI` is applied inconsistently | 9-character names already overflow phone result rows; `/` `?` `#` break joining; a `%` makes `decodeURI` throw |
| **A crash:** `/join/<a huge number>/x` passes `is_numeric`, then `std::stoi(room)` throws `out_of_range` (`websocket.cpp`, the `/join` upgrade handler). Nothing catches it (the backend uses no exceptions), so **the server terminates**. `/resume` checks `room.size() > 6`; `/join` doesn't | Any phone or script can end every party on the server |

**What the visual tests will find** (from a code audit of every view):
- Most host result lists sit in wrappers with no height inside `GameManager`'s `overflow-hidden`, so
  they're cut off with no scroll and no "+N more". Examples: teambasedPong rosters and finals,
  rightOnTime round results (about 3 rows at 720p), memoryMixer, launchParty, crazyCounting.
- Truncation works in exactly one place (the shellShuffle podium). `overflow-ellipsis` elsewhere has
  no effect without `overflow-hidden`.
- Several PlayerViews are taller than 360×640, so they overflow the short real viewports
  (`iphone-se` 375×548, `galaxy-s8` 360×612): rightOnTime, memoryMixer, crazyCounting.
- Nothing handles landscape or a desktop joiner. (`main.ts` tries `screen.orientation.lock`, which
  browsers allow only in fullscreen, and never on iOS.)
- **The system bars:**
  - `index.html` sets `viewport-fit=cover` and enables the iPhone Home Screen app mode with a
    translucent status bar, but nothing uses `env(safe-area-inset-*)`;
  - so on Android with gesture navigation (Chrome 135+), and on an iPhone run from the Home Screen,
    bottom buttons can sit under the gesture bar or the home indicator, and top content under the
    Dynamic Island;
  - separately, `App.vue`'s `<main>` and memoryMixer's PlayerView use `h-screen` (`100vh`). That's
    the height with the browser bars *hidden*, so while the bars show, the bottom of those layouts
    lies behind them.
- Host text is fixed px/rem, so on a 4K TV at 100 % it renders half size.
- Canvas result screens draw names in Pixi text: marbleMania shows at most 10 rows, and
  highwayHustle's 12th place is off the canvas.
- Unscrambled's host result screens print raw JSON (`<pre>`); it's `local_only`.

**Expect a large failing baseline.** The plan records it as a ledger instead of a rabbit hole of
fixes.

---

## T1 — Backend: recording, crowd scenarios, playability

- **Frame recorder** (`backend/src/dev/frame_recorder.h/.cpp`):
  - **The hook:** while a scenario is attached, a hook in `Party::send_message` records **every**
    frame each client receives: the lobby, the minigame, the leaderboard and pauses. Today the only
    hook is `ScenarioDirector::on_sent` in `Party::send_gamestate`, and it sees minigame frames only.
  - **Each frame records:**
    - the recipient;
    - the virtual time (`clock_ms()`);
    - the screen key: state, `GameStateType`, `MiniGameStage`, `RoundStage` and round;
    - the bytes.
  - **The opening frame:** each recipient's recording starts with its Host or Join ack, built with
    the existing `FlatbufferMessageBuilder`. So a fixture plays from the page's first socket message.
- **`PP_SCENARIO_RECORD=<dir> ./build/Tests -tc=Scenarios`** writes `<dir>/<scenario>.json` (base64
  frames per recipient).
  - Fixtures are regenerated from the current build on every run and **never committed**:
    `GameStateType` integers depend on the order the schemas were built in.
  - The frame digest stays as it is (minigame frames only).
- **Only finished games are tested** (owner decision). The two coverage cases change:
  - "Every registered minigame has a scenario" (`scenario-test.cpp`) and "…has a test row"
    (`minigame-idle-test.cpp`) require a scenario and a row only for entries **without**
    `local_only`;
  - their other half (every scenario or row names a registered game) stays as it is;
  - Unscrambled's existing scenario and test rows stay while they pass. If steering the game breaks
    them, they're removed, not fixed, and rewritten when the game is finished.
- **Crowd scenarios:**
  - one `<key>_crowd` per finished game (10 today; not Unscrambled), in `src/dev/scenarios/` and the
    `scenarios.cpp` table;
  - the spec §2 roster: 16 bots, the first 12 for HighwayHustle, names stored in their
    browser-encoded form;
  - varied scripted input written as loops;
  - expected placements recorded as usual (`PP_SCENARIO_PRINT=1`), so they double as many-player
    regression tests. Physics games are recorded on macOS arm64, as now.
- **Stress:**
  - a `players_stress` column in `tests/minigame-test-cases.h`: 32, or 0 where the registry's maximum
    is lower (HighwayHustle) or the game is `local_only` (Unscrambled);
  - the idle and removed-player loops also run at that size: the game ends, everyone gets a
    placement, nothing leaks;
  - if a game *fails* at 32 (MarbleMania's spawn row is the suspect), it gets an entry in
    `docs/known-bugs.md` (the rule is in `CLAUDE.md`, "Bugs you find"), not a quiet workaround in the
    test.
- **Playability stats:**
  - each scenario run prints, per recipient, bytes per frame and per second, plus the slowest tick;
  - the first numbers go into the spec as thresholds; then the test asserts them. No guessed
    budgets.
- **The `/join` fix:** a room-length check like `/resume`'s, with a test. It's the only app fix
  before the baseline, because it kills the server.
- **Backend CI** (`.github/workflows/backend-tests.yml`, on pull requests to `main`/`staging`):
  - Ubuntu, a Conan cache, `npm run build:nix`, configure, build `Tests`, run;
  - physics placements already skip themselves off macOS arm64.

## T2 — The frontend replay harness: Playwright, no backend

- **Setup:**
  - `@playwright/test` as a frontend devDependency;
  - `frontend/playwright.config.ts`, `frontend/tests/visual/`;
  - `npm run test:visual [-- --game <key>]`;
  - `npx playwright install chromium webkit` (only Chromium is cached on this machine).
- **The suite runs a production build** (`vite build` + `vite preview`). That keeps the VueDevTools
  overlay out, and the Plausible script is blocked.
- **A fixture plays through the real app:**
  - `page.routeWebSocket` answers the page's `/confetti/host` or `/confetti/join/…` socket with the
    recorded frames;
  - so the real `confettiStore` message handling → stores → `GameManager` → Processors → views all
    run, FlatBuffer decoding included;
  - no app code is involved in the injection (`handleMessage` is private; its only caller is
    `ws.onmessage`).
- **The page starts the real way:**
  - the host clicks "Host a party";
  - a player opens `/join?code=…`, types the roster name and joins.
- **Determinism:**
  - **The clock:** `page.clock.install()` fakes timers, `requestAnimationFrame` and
    `performance.now`. Before sending each frame, the driver advances the clock to that frame's
    recorded time, so `GameManager`'s 500 ms debounce, the Pixi rAF loop and marbleMania's
    interpolation behave as in real time, only faster.
  - **Mounts:** after a screen change, the driver waits for `data-view` before it sends more. This is
    the one hook T2 adds (spec §5).
  - **Stubs:** the GitHub releases API is answered from a stub. The suite waits for
    `document.fonts.ready`.
  - **Screenshots** use `animations: 'disabled'`.
- **Checkpoints and contexts:**
  - **When:** the last frame of each screen (spec §3), in round 1 and the last round.
  - **Contexts:** one browser context per engine and role: WebKit with an iPhone user agent, WebKit
    with the iPad's Mac user agent, Chromium with an Android user agent, and Chromium desktop.
  - **Sizes:** each context replays once, and at each checkpoint it's resized in place through its
    devices from the spec §1, then audited and screenshotted.
  - **Edge-to-edge modes** (spec §1, `edge` and `app`): a Chromium player context per mode. Before
    each device, the driver sends `Emulation.setSafeAreaInsetsOverride` through a CDP session
    (`context.newCDPSession(page)`) with that device's insets.
    - The contact sheets shade the inset bands, so a reviewer sees what sits under the bars.
    - This needs no app hook.
- **Recipients:**
  - the host;
  - for `basic`, one player;
  - for `crowd`, the longest name (roster #1), the last place and an eliminated player.
- **Pages without a fixture:** the list in the spec §4.
- **Watching:** `npm run test:visual -- --headed --realtime --game <key> --role player:<name>` replays
  at 1× in a visible browser. That covers what the deferred phone mirror was for, so the mirror is
  dropped.
- **Output** in `frontend/test-results/visual/` (gitignored):
  - `report.md`;
  - `gallery.html` for the owner;
  - **one contact sheet per screen**: all its device sizes in one labelled PNG, rendered by
    Playwright itself, so a review reads about 10 images per game, not hundreds.

## T3 — Checks, ledger, baseline

- **The checks:** one in-page audit script (`frontend/tests/visual/audit.ts`) implements the spec's
  hard checks H1–H7 and soft checks S1–S7. It runs at every checkpoint and size.
- **The known-issues ledger** is `frontend/tests/visual/known-issues.json`, with entries of the form
  `{fixture, role, screen, device, check, note}`:

  | Outcome | Result |
  |---|---|
  | A hard failure with a matching entry | **known** (green) |
  | A hard failure without an entry | **NEW** (red) |
  | An entry whose check now passes | **FIXED** (red, until the entry is removed) |

- **The baseline:**
  - `npm run test:visual -- --record-ledger` fills the ledger once;
  - then every entry is triaged with its contact sheet:
    - **a real frontend issue:** the entry stays, with a one-line note;
    - **a false positive:** the screen meets the spec, so the *check* is fixed, with the reason in
      this plan's T3 row.

  Loosening a check to turn a real issue green is never allowed. The ledger is the frontend backlog,
  grouped by game in the report.
- **Pixel goldens** (`toHaveScreenshot`) come **only after** a screen is fixed and approved in an F
  phase; a golden of a broken screen would bless it. They're macOS-only (local), like the physics
  placements. **Deferred by the owner (2026-12-21)** until visual approval is tied to the Figma
  designs: an open item in `docs/backlog.md`.

## T4 — Claude in the loop

- **New skill: `.claude/skills/verify-ui/SKILL.md`.** It tells Claude to:
  - run the suite (or `--game <key>`);
  - read `report.md`;
  - open the contact sheets for NEW and FIXED results, warnings, and every screen of the game being
    worked on;
  - review them with the spec's rubric (§6);
  - triage by the T3 rules. It never adds a ledger entry for a new game's own screens, never loosens
    a check, and flags a spec doubt to the owner instead of acting on it.
  - **Shared causes (owner, 2026-12-18):** until the F-global fixes land, every fixture fails on
    shared code: App.vue's `h-screen` (H9), no rotate overlay (H6), no phone column (H7), no
    safe-area padding (H8), and the lobby and leaderboard screens (H1). That's 450–930 results per
    game. A newly finished game's own views must pass; its shared-cause failures get ledger entries
    with the note the other games carry, once "Failures by cause" shows every NEW offender is a
    shared one.
- **Updated skills.** Building a game and finishing it become two separate steps (owner decision:
  only finished games are tested):
  - **While it's being built,** the game stays `local_only`, with no scenario, test row, crowd
    scenario or visual run. The idle and removed-player loops and the chaos bot can still be run by
    hand as a smoke test, without committing a row.
  - **When the owner says it's finished:** remove `local_only`; add the basic scenario, the
    `<key>_crowd` scenario, the test row with `players_stress`, and the spec §3 row; then run
    `verify-ui --game <key>`. It's done only with no hard failures of its own in `basic` and
    `crowd`, and no ledger entries but the shared causes'.
  - `create-minigame-backend` (its Phase 5 definition of done puts the scenario and test row in the
    build session) and `create-minigame-frontend` are rewritten around these two steps.
  - `create-minigame-schemas`: no change expected.
- **`CLAUDE.md`:** the Testing section gets the visual suite, the recorder and the backend CI job.
- **Dry run:** a fresh agent, given only `verify-ui`, triages one game's report. It must reach the
  same triage as T3.

## After T4: the F phases (a separate plan)

*Written on 2026-12-21 as `docs/archive/frontend-fix-plan.md`. The outline below was its input. Goldens
are deferred there (an open item).*

1. **Global:**
   - the name policy (the backend plus the join form);
   - the rotate overlay;
   - the phone column;
   - app shell heights (`h-screen` → `dvh`) and the safe areas (`env(safe-area-inset-*)`);
   - one shared truncate and "+N more" pattern, and the shared host auto-scroll component (spec §3);
   - the canvas name hooks.
2. **Then game by game,** in the order of the baseline's failure counts.

Each fix removes ledger entries, then adds goldens for the screens the owner approves.

## Critical files

- **New:**
  - `docs/ui-requirements.md` (T0);
  - `backend/src/dev/frame_recorder.h/.cpp`;
  - `backend/src/dev/scenarios/*_crowd*`;
  - `.github/workflows/backend-tests.yml`;
  - `frontend/playwright.config.ts`;
  - `frontend/tests/visual/` (driver, audit, report, contact sheets, `known-issues.json`);
  - `.claude/skills/verify-ui/SKILL.md`.
- **Edited:**
  - `backend/src/party.cpp` (the recorder hook);
  - `backend/src/dev/scenario_director.*`;
  - `backend/tests/scenario-test.cpp` (`PP_SCENARIO_RECORD`, stats);
  - `backend/tests/minigame-test-cases.h` (`players_stress`);
  - `backend/src/websocket.cpp` (the `/join` length check);
  - `frontend/src/components/GameManager.vue` (`data-view` only);
  - `frontend/package.json`;
  - the minigame skills;
  - `CLAUDE.md`.
- **Reused:**
  - `ScenarioDirector` (bots, virtual clock, `on_sent`);
  - `FlatbufferMessageBuilder` (the acks);
  - `tests/test-party.h`;
  - the `scenario.h` input helpers;
  - the generated `frontend/src/flatbuffers/*` (the driver's screen labels).

## Verification per phase

- **T1:**
  - `./build/Tests` is green, crowd scenarios included, on the plain and ASan builds;
  - `PP_SCENARIO_RECORD=<dir> ./build/Tests -tc=Scenarios` writes one fixture per scenario: 11
    basic plus 10 crowd (the visual suite skips `local_only` games);
  - deleting a finished game's scenario fails the coverage case; a `local_only` entry without one
    passes;
  - a long room id on `/join` gets a 400, and the server lives;
  - the CI workflow passes on a PR branch.
- **T2:**
  - `npm run test:visual -- --game shell_shuffle` replays the host and player fixtures with no page
    errors;
  - a second run gives identical PNGs for a sample of checkpoints;
  - `--headed --realtime` visibly plays the game.
- **T3:**
  - each hard check is proven on deliberately broken markup: a test page with an off-screen box, a
    clipped list and a hidden name fails exactly the matching check;
  - the full run is green against the triaged ledger;
  - deleting one ledger entry makes the run red.
- **T4:** the fresh-agent dry run of `verify-ui`.
