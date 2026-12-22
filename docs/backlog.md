# People Party — Backlog: open items, not planned

*Started 2026-12-22, when `docs/archive/frontend-fix-plan.md` was archived. It holds that plan's
"Open, not planned" list, which also carried the leftovers of the plans archived before it.*

This file lists work that is known and wanted, or a question that is open, but that no plan
schedules yet: deferred upgrades, test infrastructure, product questions and small follow-ups.

**How to use it:**
- **Add** an item when a plan is archived with open work, or when a session finds work it doesn't
  do that is neither a bug nor a UI suggestion. Say where it came from and who deferred it.
- **When a plan takes an item on,** move it into that plan and remove it here. Remove an item once
  it's done or the owner drops it.
- **Not here:** a bug (`docs/known-bugs.md`), or a screen that could look or work better
  (`docs/ui-suggestions.md`).

---

## Deferred by the owner

- **Pixel goldens** (`toHaveScreenshot`). The test plan's T3 meant to add goldens for each screen an
  F phase fixes and the owner approves. The owner deferred them on 2026-12-21, to tie visual
  approval to the Figma designs once that is worked out. Until then, the DOM checks and the rubric
  review are the only visual gates. Known detail for later: WebKit's emoji raster noise needs a
  small threshold (T2's determinism note in `docs/archive/test-infrastructure-plan.md`).
- **Dependency upgrades** (frontend infrastructure plan, row D, deferred by the owner):
  - the Node 20.11.1 pin (`frontend/dockerfile`, `frontend-checks.yml`) blocks Vite 7/8,
    plugin-vue 6 and ESLint 10, which need ^20.19;
  - typescript-eslint 7.18 caps TypeScript below 5.6, so a TypeScript bump needs the ESLint 9
    flat-config migration first, which newly enforces `no-explicit-any` (about 9 sites);
    TypeScript 7 can't be used (vue-tsc needs its JS compiler API);
  - Pinia 3 is a trivial bump; Pinia 4 needs TypeScript 5.6 or later;
  - Tailwind v4 raises the browser floor to about Safari 16.4: a device-support decision.

## Product questions

- **Players joining during a minigame.** The registry's `max_players` is checked only when a game
  starts (`Game::next_state`), and joining isn't blocked mid-game. highway_hustle's lane fix (bug 8
  of the fix plan) makes that game safe; whether a late joiner should wait in the lobby is a product
  question.
- **"Wrong code" vs "name taken"** on the join form. Both are an HTTP 400 on the WebSocket upgrade,
  which a browser can't read, so both show the same message. Telling them apart needs the backend
  to accept the socket and answer with a reason. The spec only asks that each error page fits. (A
  name that breaks the name policy is caught by the form before it connects, with its own message.)

## Follow-ups

- **Game logos.** Highway Hustle, Marble Mania, Right on Time, Shell Shuffle, Teambased Pong and
  Unscrambled have no `{gameName}Logo.svg` in `frontend/public/assets/games/{gameName}/`, so
  their settings tile shows the name as text and their introduction shows no logo.
  `npm run check:minigames` warns about each one.
- **Start with no minigame enabled** (backend phase 4): the lobby's Start button is disabled only
  without players. With every minigame off, the backend ignores Start and the host gets no
  feedback.
- **The wrapper's round and timer** (backend phase 3): only launch_party reads `round`/`max_rounds`
  from `MiniGamePayloadType` for a "round X/N" display, and no view reads `Message.timer`.
- **Stale taps across rounds** (backend phase 3): phones don't send the round with their input, so
  the backend can't drop a tap meant for the round before.
- **A snapshot on resume** (frontend infrastructure plan, row E): after a page reload mid-minigame,
  the view waits for the game's next payload. A game that doesn't stream needs a `client_resumed`
  override that resends its screen; marble_mania, launch_party, teambased_pong and
  `RoundMiniGame`'s round result have one.

## Test infrastructure

- **The visual suite in CI.** It needs Playwright's browsers and about 18 minutes on 10 cores.
