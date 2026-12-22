---
name: verify-ui
description: "Run the People Party visual suite (npm run test:visual), read its report and contact sheets, review the screens with the spec's rubric, and triage every result against the known-issues ledger. Use when: a finished minigame's views changed, shared frontend changed (App.vue, main.css, GameManager, the lobby, the leaderboard, the join or host page), a minigame is being finished, an F-phase frontend fix, triaging visual-suite results or untriaged ledger entries, or checking how screens look on phones, tablets, laptops and TVs."
---

# Verify UI

The visual suite replays recorded games through the real production frontend, without a backend:
- the fixtures are the backend scenarios' recorded frames;
- every screen is screenshotted at every device size of the spec;
- each screenshot is audited with the spec's checks;
- the hard failures are judged against a ledger of the failures the frontend already has.

This skill covers four things: running the suite, reading its output, reviewing the screens, and
triaging the results.

**Read first, every time:**
- **`docs/ui-requirements.md` in full.** It's the spec: devices (§1), names (§2), screens and
  scrolling (§3), layout per context (§4), the checks (§5), the review rubric (§6).
- **`docs/known-bugs.md`:** the entries about the game or the shared code you're working on.

A game that is still `local_only` has no scenarios, so it has no fixtures, and the suite skips it.
Only finished games are tested (owner decision).

## The rules

These come from `docs/archive/test-infrastructure-plan.md` and the spec's header. They aren't negotiable.

- **The spec comes first, the frontend is fixed to meet it.** A test is never bent to match a view
  that breaks the spec.
- **A hard failure is fixed in the frontend, or listed in the ledger** with a note on its cause:
  `frontend/tests/visual/known-issues.json`.
- **A check changes only when it's wrong,** meaning it flags a screen that meets the spec:
  - it comes with a case in `tests/visual/audit.spec.ts` that fails without the fix;
  - the reason goes in your report, and in the current row of a plan in force, if there is one.
  - Loosening a check to turn a real failure green is never allowed.
- **The spec changes only with the owner's approval.** If you doubt a rule, ask; don't act on the
  doubt.
- **Never add a ledger entry for a new game's own screens.** A newly finished game's own views must
  pass. Its fixtures get entries only for **shared causes** (see "A shared cause" below). This was
  the owner's decision on 2026-12-18. The F phases fixed every shared cause the ledger held
  (2026-12-21), so a newly finished game normally gets no entry at all.
- **A reviewer's judgement** (the §6 rubric, a warning) never becomes a ledger entry or a check
  change on its own. On a screen your task changed, fix it unless it needs the owner's call;
  otherwise it goes in `docs/ui-suggestions.md` and in your report to the owner.

## Running

**Once per machine:**
- `npx playwright install chromium webkit`;
- the backend configured in `backend/build` (`CLAUDE.md`, "Backend only"), with the schemas from the
  same `npm run build:*` run as the frontend's generated FlatBuffers;
- the network on the first run, which caches the Google Fonts in `node_modules/.cache/pp-visual/`.

**Every run:** port 4173 must be free.

```bash
cd frontend
npm run test:visual -- --game <key>      # one game: both fixtures, host and players
npm run test:visual -- --game pages      # the join form, the "Joined!" card, the host landing page
npm run test:visual -- --game audit      # the checks' proofs (audit.spec.ts), after a check change
npm run test:visual                      # everything (about 18 min on 10 cores)
```

The run first builds `Tests` in `backend/build` and records the fixtures. Then it replays them,
audits every screenshot and writes `frontend/test-results/visual/`.

**Narrowing a run:**
- `--fixture basic|crowd`;
- `--role host|player|player:<typed name>`;
- `--fixtures <dir>` replays fixtures you already have (`test-results/visual/fixtures`) instead of
  recording them.

**Watching one replay at real speed:**
`--headed --realtime --game <key> --role player:<name> [--device iphone-se]`.

**Timing:** a DOM-only game takes about 2 minutes (right_on_time: 26 replays, 714 screenshots, 46
sheets). The host replays of the four continuously drawn Pixi
games (business_bailout, crazy_counting, highway_hustle, marble_mania) take 8–12 min each. So run
long runs in the background.

| What you changed | Run |
|---|---|
| A finished game's views | `--game <key>` |
| Finishing a game (its scenarios are in) | `--game <key>` |
| Shared frontend: App.vue, main.css, GameManager, the lobby, the leaderboard, Introduction, ConnectionStatus, the stores | `--game <key>` for a quick look while working, then **an unfiltered run** before you call it done |
| The join or host page, the router | `--game pages` |
| A check (`audit.ts`, `checks.ts`, `screens.ts`) | `--game audit`, then an unfiltered run |

**Exit status:** the run is **red** on any of these:
- a **NEW** failure: a hard failure that has no entry;
- a **FIXED** one: an entry whose check now passes;
- a **STALE** entry: one that nothing audits any more. Only an unfiltered run judges STALE;
- a harness failure;
- a malformed ledger.

Known failures are green. The last lines of the output give the counts and the paths.

**After you change frontend code,** also run `npm run type-check`, `npm run lint:check` and
`npm run format:check` in `frontend/`.

## Reading `report.md`

**Run the suite yourself before you read anything in `frontend/test-results/visual/`.** The folder
holds whatever the last run left: a report, sheets or records from before your change, or from
before the ledger was edited, are stale, and their notes and counts mislead.

`frontend/test-results/visual/report.md` opens with the verdict and the counts. Its sections appear
only when they have content:

| Section | What to do |
|---|---|
| Ledger problems | Fix `known-issues.json` first: nothing else is judged right until it parses |
| NEW failures | Triage each one (below). Each line gives the check, fixture, recipient, screen, device, the message, up to 3 offenders and a link to its sheet |
| FIXED | Confirm each one on its sheet, then prune it (below) |
| STALE | A screen no longer audited. Re-key or prune it (below) |
| Untriaged ledger entries | Entries recorded with `--record-ledger` that still have no note. Triage each one |
| Failures by cause | Every failure (known and NEW) grouped by check and offender, with its counts and games. Use it to tell a shared cause from a game's own |
| Known issues by game | The backlog, by game and check, with the triage notes |
| Warnings by game | The soft checks S1–S7. Review them with the rubric; they never fail the run |
| §3 screens H3 never matched | An `H3_SCREENS` row in `tests/visual/screens.ts` that matched no screen of a game that was played. Fix the pattern (the real keys are the sheet folder names); never delete the row |
| Replays | One row per replay: its status, checkpoints, NEW and known counts, page errors, time |
| Harness failures | The replay couldn't run (below). Never a ledger matter |
| Notes | Harness notes. A join-form start retried in WebKit because the typed name went into a code box is a harness quirk of the paused clock. A retry because "the name field never appeared" is a real failure, never expected (the stylesheet race behind it was fixed on 2026-12-21): its page errors are in H5, so find the cause |
| Screens without a checkpoint | Screens no checkpoint captured, with the reason (e.g. `MemoryMixerRoundResult`, whose frame is labelled by the data message after it, spec §3). For a game you're finishing, check that every screen it shows is captured somewhere |

## Contact sheets

There is one PNG per screen of each replayed recipient, holding every device size of its context:
`frontend/test-results/visual/sheets/<scenario>/<recipient>/<screen key with / as __>.png`.
For example: `sheets/right_on_time_crowd/host/host__minigame__RightOnTimeRoundResult__r1.png`.

**Recipients:**
- `host`;
- `p0`: the one player of a `basic` fixture;
- in a `crowd` fixture, three players:
  - `p0-longest`: roster #1, `WWWWWWWWWWWWWWWW`;
  - `p<i>-last`: the last place;
  - `p<i>-mid`: the middle placement.

**Screen keys** follow spec §3: `<role>/lobby`, `<role>/minigame/<GameStateType>[/r<n>][/round-result][/before-input]`
and `<role>/leaderboard/<type>`. The pages are `player/page/<name>` under the `pages` fixture.

**Reading a sheet** (open it with the Read tool):
- Each thumbnail's caption gives the device id, the viewport size and the project. The `edge` and
  `app` modes are marked.
- **Badges:**
  - red `H2 NEW`: a new failure;
  - orange `H2`: a known one, untriaged included;
  - green `H2 fixed`: a listed one that now passes;
  - grey `S5`: a warning.
- Each hard failure's offenders are outlined in its badge's colour.
- **Hatched red bands** are the system bars of the `edge` and `app` modes. Text or a control there
  is hidden on a real phone (H8).

**Which sheets to open:**
- every NEW, FIXED and untriaged result;
- the warnings you review;
- **every sheet of the game you're working on**, host and each player recipient: that's the
  rubric review.

Sheets cost tokens, so open what you need, but don't skip that list. `gallery.html` shows every
sheet for the owner in a browser.

## The records: every screenshot's results

The report caps its lists at 200 lines, and the "Untriaged ledger entries" section shows up to 3
offenders per result. For the whole picture, the run writes one JSON record per replay to
`frontend/test-results/visual/records/<scenario>--<recipient>--<project>.json`.

**What a record holds:**
- `scenario` is the full name (`right_on_time_crowd`), `fixture` is `basic` or `crowd`, and `game`
  is the registry key. The ledger's `fixture` is the record's `scenario`.
- `label` is the recipient (`host`, `p0-longest`, …).
- `checkpoints[]` has a `key` (the screen) and `shots[]`. Each shot has its `device`, its `file`
  and its `audit`:
  - `applies`: the checks that ran;
  - `failures[]` and `warnings[]`, each `{check, message, offenders[{path, detail, text, rect}]}`.
- `errors[]` holds the page errors (H5); `problems[]` and `notes[]` hold the harness's.

**Every hard failure of one game's results, by screen, check and device:**

```bash
cd frontend
node -e 'const fs = require("fs"), dir = "test-results/visual/records"
for (const f of fs.readdirSync(dir).filter((f) => f.startsWith("right_on_time"))) {
  const r = JSON.parse(fs.readFileSync(`${dir}/${f}`))
  for (const c of r.checkpoints) for (const s of c.shots) for (const x of s.audit?.failures ?? [])
    console.log(r.scenario, r.label, c.key, s.device, x.check, "|", x.message, "|",
      x.offenders.slice(0, 3).map((o) => o.path + (o.detail ? ` (${o.detail})` : "")).join("; "))
}'
```

## The ledger

`frontend/tests/visual/known-issues.json` is about 500 KB, so don't read it whole.

**What an entry holds:** `{fixture, recipient, screen, check, devices[], note}`. That's one contact
sheet and one check, with the devices it fails at.

**What it can't tell:** the ledger knows *that* a check fails on a screen at a device, not *why*. A
second cause on an already failing screen stays "known", so the offenders in the report matter.

**Querying it:**

```bash
cd frontend
npx tsx -e "import { loadLedger } from './tests/visual/ledger.ts'
for (const e of loadLedger().entries)
  if (e.fixture.startsWith('right_on_time')) console.log(e.recipient, e.screen, e.check, e.devices.join(' '), '|', e.note)"
grep -o '"note": "By design (owner[^"]*' tests/visual/known-issues.json | sort -u   # the owner's rulings
```

**Changing notes, re-keying a screen, or removing an entry:** go through `writeLedger`. It sorts the
entries and formats the file as `format:check` wants, and an unchanged ledger round-trips byte for
byte.

```bash
npx tsx -e "import { loadLedger, writeLedger } from './tests/visual/ledger.ts'
const notes: Record<string, string> = {
  // fixture|recipient|screen|check → the note
  'right_on_time_crowd|host|host/minigame/RightOnTimeRoundResult/r1|H2': 'Host: …'
}
const { entries } = loadLedger()
for (const e of entries) {
  const note = notes[[e.fixture, e.recipient, e.screen, e.check].join('|')]
  if (note) e.note = note
}
writeLedger(entries).then(() => console.log('ledger written'))"
```

**Recording and pruning** happen at the end of a run, so add the flag to the run whose results you
mean:
- `--record-ledger` adds every NEW failure, with the note `untriaged`. Give each a note at once;
- `--prune-ledger` drops the FIXED devices, and in an unfiltered run the STALE ones; an entry with
  no device left goes.

`--fixtures test-results/visual/fixtures` saves re-recording the fixtures for that run.

## Triage

For each NEW, FIXED, STALE or untriaged result:
1. open its sheet;
2. read its message and offenders (the report line, "Failures by cause");
3. decide which case below it is.

Judge by the spec's words in §4 and §5, not by how much work the fix is.

### 1. The screen breaks the spec

The offender is real: cut text, a list running past the edge, a control off screen or under a bar, a
height from `vh`.

- **In the code your task is about** (the game you're finishing or changing, or the shared code you
  changed): **fix the frontend** and re-run. Never record it.
- **Anywhere else:** the failure is listed with a one-line note. That means a baseline, the failures
  a check fix uncovered, untriaged entries, or an issue outside your task.

**How to write a note:**
- **What a person sees, then why:** the element and the CSS behind it, and the spec rule when it
  helps. Start with the part of the screen when that isn't obvious (`Host:`, `Player:`, the list's
  name).
  - Example: "Player: the view is taller than the GameManager box at this size, which cuts its
    bottom without a scroll (first cut: button.eject-button)."
- **Reuse wording exactly:** when the same cause is already listed for another fixture, recipient or
  game, and it does the same thing there, copy that note word for word. The report groups by note.
- **Be accurate over uniform:** when the same cause plays out differently on this screen (the view is
  cut at the top and the bottom, not only the bottom), write what's true. Keep the shared wording's
  start, so the two notes still read as one cause.
- **Two causes on one entry:** name both ("A second, real cause at win-laptop and old-laptop: …").

### 2. A shared cause

A shared cause is a failure whose fix lives outside the game's folder: the app shell (`App.vue`,
`main.css`, `PlayerFrame`, `GameManager`), the introduction, the lobby or the leaderboard. The F
phases fixed every one the ledger held (2026-12-21): its heights (H9), the rotate overlay (H6), the
phone column (H7), the safe-area padding (H8), and the lobby and leaderboard lists (H1). Since then
the ledger holds only the owner's three rulings (section 5), and the shared screens pass in every
game's fixtures, so a new game's fixtures should show no shared cause either.

**Telling one from the game's own failure:**
- **H9:** an offender is a CSS rule (`.h-screen { height: 100vh }`), and a NEW line shows the
  element it sizes in brackets after it. It's the game's own `vh`, `lvh` or `h-screen` unless that
  element belongs to the shell (`main`, `PlayerFrame`'s column, `GameManager`'s box).
- **H1 and H3 on the lobby or the leaderboard:** shared. They aren't the game's screens, but check
  that nothing of the game is shown there.
- **H6, H7 and H8 on the game's own screens:** the game's own, now that the shell has the overlay,
  the column and the padding: content wider than the 480 px column, or a control placed with fixed
  offsets past the padding.
- **Anything else is the game's own:** H1–H5 on its minigame screens, for example. H2's "Host: the
  view is taller than the GameManager box …" names the shell's box, but the view inside it is the
  game's.

**If a NEW failure is shared after all**, it shows on the same shared screen in other games'
fixtures too, so run unfiltered to see where:
- **the shared code is part of your task:** fix it there, as section 1 says;
- **otherwise:** record it with `--record-ledger`, one note for every fixture it fails on, word for
  word, and name it in your report.

**The procedure for a new game:**
1. Run `--game <key>`. Every failure is NEW, since the game has no entries.
2. In "Failures by cause", sort every row that names the game as shared or the game's own, as above.
3. Fix every own failure, and re-run until no NEW result is left but a shared one (normally none).
4. If one is left, handle it as above. Re-run: green, and no untriaged entries.

### 3. The check is wrong

The screen meets the spec, but the check flags it. T3 found eight such cases: text judged by its
font box instead of its line box, an engine difference in scroll sizes, a face turned away, and
others (the T3 row of `docs/archive/test-infrastructure-plan.md`).

1. Fix the check in `tests/visual/audit.ts` (the in-page audit) or `checks.ts` (the clock-driven
   parts).
2. Add a case to `tests/visual/audit.spec.ts` that fails without the fix, and run `--game audit`.
   Both engines must be green.
3. Note the fix and its reason in the current phase's row.
4. Run unfiltered. `--prune-ledger` removes what the fix cleared. A real failure the fix uncovered is
   recorded with `--record-ledger` and given its note at once.

Never change a check just because fixing the frontend is hard. If you can't show that the screen
meets the spec, the check stays.

### 4. A check misses a failure

The sheet shows a screen that breaks the spec, but the check that covers it passes. For example,
before 2026-12-21 a name cut off by an outer box, inside a scroll container that never scrolls,
passed H3(c); the owner then approved the stricter rule.

- Don't change the check on your own. Making a check stricter brings NEW failures across games, so
  it's the owner's decision.
- Add a `docs/known-bugs.md` entry, "visual suite: …", with the case, a fix idea (a proof case in
  `audit.spec.ts` that fails without it) and the spec words it touches. Put it in your report.
- If another check already flags the screen, its note can say so. If none does, the screen is in no
  backlog: say so in the report.

### 5. The spec is unclear, or seems wrong

1. **Look for an existing owner ruling:**
   - the "By design (owner, <date>)" notes in the ledger (the grep above);
   - the decisions and phase rows of `docs/archive/test-infrastructure-plan.md`, above all T3's "Questions
     for the owner, answered on 2026-12-18". That's where the rulings live when the ledger's notes
     are gone. On that date, three screens were ruled by design: right_on_time's flip clock (H2),
     crazy_counting's "Submitted" list (H3) and teambased_pong's `TeambasedPongRoundResult` (H3).
   - A ruling's note starts with `By design (owner, <date>):`, then the ruling, then "not a frontend
     fix", and then any second, real cause on the same entry.
   
   A ruling that covers the case decides it. A "by design" entry stays in the ledger with the
   ruling's note: neither the spec nor the check changes.
2. **If there's no ruling, change nothing.** Note the entry as
   `Open question (owner): <the question and your proposal>` (or leave a NEW failure as it is), and
   put the question in your final report. Spec wording proposals go to the owner, not into the spec.

### 6. A bug, not a layout issue

The screen shows wrong data: a missing player, a stale round, a wrong name. Handle it by `CLAUDE.md`,
"Bugs you find": fix it if it's small and inside your task, or add an entry to `docs/known-bugs.md`.
When a visual check fails because of it, the ledger note points at that entry: "… (known-bugs:
<game>: <title>)".

### 7. A harness problem

These show in Harness failures, or as a replay with status `failed`:
- "the minigame view … never mounted";
- "the page closed its socket";
- "font not cached";
- "unexpected external request".

The replay didn't run, so nothing was checked. Find the cause:
- **The app:** a view that throws on mount. The H5 page errors in the replay row say why.
- **The harness:** `driver.ts`, `stubs.ts`, `fixtures.ts`.

Never answer it with a ledger entry. A harness change is test code: keep the `audit.spec.ts` proofs
green and note it in the phase row.

### FIXED and STALE

- **FIXED:** open the sheet first. The screen must show what the spec wants: the list whole, the
  control on screen, the name readable.
  - If so, prune it: `--prune-ledger`, or `writeLedger` without those devices.
  - A screen that "passes" because its content vanished, or because the screen changed, is a
    regression: fix it, don't prune.
- **STALE** (unfiltered runs only): the screen key no longer occurs, or the check no longer applies
  there. That means a renamed payload, a changed screen-key rule, or a moved checkpoint.
  - If the same failure now shows as NEW under the new key, re-key the entry (`screen`, the same
    note) with `writeLedger`. That's moving an entry, not adding one.
  - Otherwise prune it.

## Review with the rubric (spec §6)

The checks can't see everything. For every sheet of the game you're working on, and for the
warnings, ask the spec's five questions:
1. Readable from 3 m on the TV? Names and results should be at least 24 px at `tv-1080`.
2. Nothing cut off or squeezed?
3. Usable with one thumb?
4. Does every size look intended? Not a stretched phone view, and not a tiny island on `tv-4k`.
5. Consistent with the other games?

Write the findings down by screen and device, with a suggestion. They go in the final report, never
in the ledger or a check. Each one you don't fix (above) also gets an entry in
`docs/ui-suggestions.md`, unless that file lists it already or under "Decided"; so does a soft
warning in the report that isn't listed there yet.

## Done

- **Work on a finished game or on shared code:**
  - no NEW and no FIXED;
  - no STALE (in an unfiltered run, whenever shared code or a check changed);
  - every ledger entry has a real note (none `untriaged`);
  - the rubric review is in the report.
- **Finishing a game:** the same, plus:
  - no hard failure of its own in `basic` or `crowd`, on any recipient;
  - it has no ledger entries but a shared cause's (section 2), each named in the report;
  - its `H3_SCREENS` rows matched (no "never matched" line);
  - every screen it shows has a checkpoint, or the report says why not.

## The final report

Tell the owner:
- the verdict and counts (NEW, FIXED, STALE, known, warnings);
- what you fixed in the frontend;
- what you pruned or recorded, and why;
- any check fix, with its proof case;
- open questions, each with a proposal;
- the rubric findings, and the entries added to `docs/ui-suggestions.md`;
- bugs added to `docs/known-bugs.md`.

Point at the contact sheets that show each point.
