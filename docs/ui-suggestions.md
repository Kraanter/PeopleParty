# People Party — UI suggestions for the owner

*Started 2026-12-22 with the soft warnings and review findings left after the frontend fixes
(`docs/archive/frontend-fix-plan.md`, F13).*

This file lists what a screen could do better without breaking a rule of `docs/ui-requirements.md`:
the visual suite's soft warnings (S1–S7), the review findings of its rubric (§6), and the checks
only a real device can do. Each one waits for the owner's decision: do it, or keep the screen as it
is.

**How to use it:**
- **Add** a finding when a session sees one it doesn't act on: a soft warning in the visual suite's
  report, or a rubric finding of the `verify-ui` skill. Mention it in that session's final report.
  First look under "Decided" below: a finding the owner already ruled on isn't added again.
- **Write each entry so it's enough on its own** for a session to act on, using the format below.
  The contact sheets aren't committed, so name the screen key and the device instead.
- **Order:** what a player or a host notices most first. Number the entries again when one is added
  or removed.
- **When the owner decides:** to do it, the session that does it removes the entry. To keep the
  screen as it is, move the entry to "Decided" as one line with the date and the reason, so later
  reviews don't raise it again.
- **Not here:** a bug (`docs/known-bugs.md`), or a failing hard check (H1–H10: fix it, or list it in
  `frontend/tests/visual/known-issues.json`, as the `verify-ui` skill says). A soft warning on a
  screen your task changed is fixed in that task, like a hard one, unless the fix needs the owner.

**Entry format:**

```markdown
## N. <game or screen>: <what a person sees, in a few words>

- **Seen:** the screen key, the devices, and the soft check with its count, or the rubric question.
- **Why it matters:** who notices it, and how much.
- **Where:** the files and components.
- **Suggestions:** one or more, with what each would touch.
- **Found:** the date and the session or phase.
```

---

## 1. rps_bracket: the winner line lies over the dimmed bracket

- **Seen:** host, the last screen (`host/minigame/RPSBracketHost` once the final is played), at
  every host size; S5 ×18 (basic and crowd, 9 sizes each). The "Winner: <name>" line crosses the
  bracket's middle row, and the slots' names show through behind its letters.
- **Why it matters:** low. The line is large and readable, but from across a room the names behind
  it make it look cluttered.
- **Where:** `frontend/src/components/rpsBracket/RpsBracketGameView.vue`, the winner overlay
  (`absolute inset-0 z-20 … bg-black/75`).
- **Suggestions:**
  - put the line in a solid band (`bg-black`, full width, some vertical padding), so the bracket
    shows above and below it but not through it;
  - or hide the bracket on this screen and show the winner alone (a darker overlay, `bg-black`);
  - or move the line above the bracket, if the bracket shrinks to leave room for it.
- **Found:** 2026-12-21, the F13 run (rps_bracket's overlay was reworked in F8).

## 2. teambased_pong: the last round result is only "<name> Wins!"

- **Seen:** host, `host/minigame/TeambasedPongRoundResult` after the last round (r2 in basic, r4
  in crowd). S7 ×2 at `tv-4k` (the content covers 17 % of the screen); the screen is the same at
  every host size, but S7 only measures 4K.
- **Why it matters:** low. For a few seconds the TV shows one line at the top of an empty screen,
  which looks unfinished, before the final results.
- **Where:** `frontend/src/components/teambasedPong/HostView.vue`, the RoundResult view: with no
  next round (`has_next_round` false) it shows only the winner line.
- **Suggestions:**
  - after the last round, show the winning team's players (or the winner) in the space the next
    teams use, under the line;
  - or centre the line on the screen and make it larger, as a title card;
  - or skip this round result after the last round and go straight to the final results (a backend
    change in `teambased_pong_minigame.cpp`, and its scenarios' screens).
- **Found:** 2026-12-21, the F13 run.

## 3. Checks on real devices

The visual suite emulates these, so only a real device shows whether they work:
- **iPhone, added to the Home Screen** (no browser bars): the safe areas at the top (the notch or
  Dynamic Island) and at the bottom (the home indicator), on the join form and in a game.
- **Android with gesture navigation:** nothing sits under the gesture bar.
- **The rotate overlay:** turning a phone to landscape shows "Rotate your phone to portrait", and
  turning it back returns to the game where it was.
- **The host lists' auto-scroll on a TV, from across a room:** the 1 s hold and the 3 s pass (spec
  §3) and the speed limit (`AutoScrollList`'s `maxRemPerSecond`, 10 rem/s) are readable.

Found: 2026-12-21, F1–F13 (`docs/archive/frontend-fix-plan.md`). Remove a line once the owner has checked
it, and add a known bug or a suggestion for anything it shows.

---

## Decided

The owner's rulings on earlier findings, so they aren't raised again (one line each: the finding,
the date, the reason).

- **right_on_time's flip clock, S5 (its half cards overlap):** keep. It follows from the owner's
  ruling on the clock's H2 entries (2026-12-18, in the ledger): a split-flap clock's halves are
  drawn that way.
