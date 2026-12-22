# People Party — Known open bugs

*Started 2026-12-15 with the bugs that phase T1 of `docs/archive/test-infrastructure-plan.md` found and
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
  fixed" line lists. If the bug is in the latest release, the fix gets a line in
  `docs/changelogs.md` (`CLAUDE.md`, "The changelog").
- **Not here:** a screen failing a frontend visual check. It goes in that suite's known-issues ledger
  (`frontend/tests/visual/known-issues.json`). Nor a soft warning or a review finding on a screen
  that meets the spec: `docs/ui-suggestions.md`.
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
- **Planned in:** (optional) the plan and phase that fixes it, with any owner decision.
```

---

## 1. business_bailout: a sale at price 0 doesn't count as a sale

- **Impact:** low. A player who presses Sell while the price is exactly 0 stays unlocked (the button
  stays live and they can sell again later), and if they don't, the result graph shows them under
  "Didn't sell". Their placement is the same either way (both are worth 0).
- **Where:** `BusinessBailout_Minigame::process_input`, `send_player_data` and `send_host_data`
  (`backend/src/minigames/business_bailout/business_bailout_minigame.cpp`); the frontend's
  `parseBusinessBailoutHostPayload` (`frontend/src/components/businessBailout/parser.ts`) and
  `ResultGraph.vue`'s `sellers`/`holders`.
- **What happens:** `player_bail_values` holds 0 for "not sold yet", and a sale stores the current
  `value`. The path is clamped at 0 when it dips below zero mid-game (and ends on 0), so a sale can
  store 0, which reads as "not sold": `process_input` accepts a second sale, `locked` stays false, and
  every payload (host, result) reports the player like a non-seller. The frontend follows the
  backend's rule (value 0 = not sold) on purpose, so it can't tell them apart.
- **How it was found:** reading the code for F7 of `docs/archive/frontend-fix-plan.md` (2026-12-21), while
  deciding how the result graph shows the players who never sold.
- **How to see it:** none of the scenarios sells at 0. A test that steps the game until `value` is 0
  and sends a `BusinessBailoutPlayerInput` then sees the player's `locked` still false.
- **Fix idea:** keep "sold" apart from the price: a `std::set<Client*, ClientIdLess>` of sellers (or
  `std::optional<int>` values), used by `process_input`, the `locked` flag and the everyone-sold
  speed-up; then add a `sold` bool to `PlayerBailout` and `FBBusinessBailoutResultPair` so the
  frontend reads it instead of `value > 0` (schema change, `npm run build:*`).
- **When fixed:** `parser.ts` and `ResultGraph.vue` read the flag (their comments name this entry);
  add a backend test for a sale at 0; the business_bailout scenarios' digests change only if the
  schema does.
