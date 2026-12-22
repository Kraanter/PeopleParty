# People Party — UI requirements

*Created: 2026-12-14, phase T0 of `docs/archive/test-infrastructure-plan.md`.*

**Status: reviewed by the owner on 2026-12-14.** The review answers are applied (see the decisions in
`docs/archive/test-infrastructure-plan.md`). §7 was added on 2026-12-15 in T1, with budgets the owner set
from the first measurements. Three §3 rules were added on 2026-12-18 in T3, approved by the owner:
the wider `/round-result` split, the `/before-input` checkpoint, and H3 in round 1 for elimination
games. On 2026-12-21 the owner approved three changes: §5's H2 row now says what its check does,
H3(c) counts a scroll container only when it is the box hiding the name (whole on screen, and able
to scroll), and §7's teambased_pong exception is gone (its prep traffic was fixed).

This is the spec the visual tests check against. Each check in the suite comes from a rule here, and
the rules come first:

- **A failing check means the frontend breaks the spec.** The fix goes in the frontend, or the
  failure goes into the known-issues ledger until it's fixed (`docs/archive/test-infrastructure-plan.md`,
  "Known-issues ledger").
- **A check is changed only when it's wrong:** it flags a screen that meets this spec. The reason
  goes in the plan's phase notes.
- **A rule here is changed only with the owner's approval.** Never change one to turn a test green.

---

## 1. Devices

### The visible viewport

Each test size is a real device, measured as the area its browser actually shows, with its bars
visible, not its screen size:

- Phones hide the bars while you scroll, so this is the worst case, and it's the size a page gets
  when it first loads.
- Example: an iPhone 15's screen is 393×852, but Safari gives a page 393×659.

**Where the numbers come from:**
- **Playwright's device presets** (`playwright-core` 1.65) supply each phone's user agent, touch
  support and DPR.
- **Newer presets** (iPhone 11 Pro and later, Pixels) already subtract the browser bars, so their
  viewport is used as is.
- **Older presets** list the full screen. For those, the bars are subtracted here:

  | Platform | Subtracted from the screen height |
  |---|---|
  | Safari on a home-button iPhone (SE) | status bar 20 + Safari's bottom bar ≈ 99 |
  | Chrome on Samsung | status bar 24, address bar 56, navigation buttons 48 (Samsung's default) |
  | Chrome on Samsung, landscape | status bar 24 + address bar 56 from the height; the navigation buttons 48 from the width |
  | Windows laptop, Chrome maximised | taskbar 48 + Chrome's tab strip and toolbar 85 |
  | MacBook, Chrome window filling the screen | menu bar 37 + Chrome 85 + Dock 69 |
  | MacBook, browser fullscreen | the strip beside the camera notch, 37 (macOS keeps fullscreen windows below the notch) |
  | TV or projector, browser fullscreen (F11) | nothing |

**Engines:** iPhones and iPads run in **WebKit** (Safari's engine), and everything else in
**Chromium**. Layout doesn't depend on DPR, so devices of one engine and role share one browser
context, resized in place.

### Phones and tablets (player views, portrait)

| Id | Device class | Playwright preset | Visible viewport | Engine | Why it's in |
|---|---|---|---|---|---|
| `iphone-se` | iPhone SE 2nd/3rd gen, iPhone 6–8 | `iPhone SE (3rd gen)` | 375×548 | WebKit | The shortest iPhone still in use (sold until 2025) |
| `iphone-x` | iPhone X / XS / 11 Pro / 12–13 mini | `iPhone 11 Pro` (the X's screen) | 375×635 | WebKit | The narrow iPhone class |
| `iphone-15` | iPhone 13 – 16 | `iPhone 15` | **393×659** | WebKit | **Primary phone**: today's most common iPhone size |
| `iphone-max` | iPhone 16/17 Pro Max | `iPhone 17 Pro Max` | 440×763 | WebKit | The largest iPhone |
| `galaxy-s8` | Galaxy S8 / S9 | `Galaxy S8` | 360×612 | Chromium | An older Samsung: short |
| `galaxy-s24` | Galaxy S24 | `Galaxy S24` | 360×652 | Chromium | Current Samsung flagship |
| `galaxy-a55` | Galaxy A-series | `Galaxy A55` | 480×912 | Chromium | Samsung's best-selling series. The widest phone, right at the column limit |
| `pixel-9` | Pixel 9 | `Pixel 9` | 360×732 | Chromium | Stock Android with gesture navigation |
| `zoomed-320` | A Samsung with a larger display zoom | `Galaxy S9+` | 320×530 | Chromium | The 320 px floor. Real for anyone who zooms their display |
| `ipad` | iPad 10th/11th gen | `iPad (gen 11)`, but with the Mac user agent iPadOS Safari sends by default | 656×944 | WebKit | Tablet: the phone column applies (§4). iPadOS Safari reports a Mac (`MacIntel`), but `isMobile()` falls back to `maxTouchPoints > 1`, so an iPad counts as mobile: `/` sends it to `/join` and `--vh` is set. The test context reports 5 touch points, as a real iPad does |

**Landscape** (only the rotate overlay is checked, §4):

| Id | Preset | Visible viewport | Engine |
|---|---|---|---|
| `iphone-15-land` | `iPhone 15 landscape` | 734×343 | WebKit |
| `galaxy-s24-land` | `Galaxy S24 landscape` | 732×280 | Chromium |

### Hosts (laptops in a maximised window; TVs and projectors fullscreen)

| Id | Setup | Visible viewport | DPR | Why it's in |
|---|---|---|---|---|
| `tv-1080` | TV or projector at 1080p | **1920×1080** | 1 | **Primary host**: the party on the TV |
| `win-laptop` | Windows laptop, 1080p panel at 125 % scaling | 1536×731 | 1.25 | The most common laptop |
| `macbook` | MacBook Air 13", Dock visible | 1470×765 | 2 | A windowed Mac: the tighter case |
| `macbook-full` | MacBook Air 13", browser fullscreen | 1470×919 | 2 | 16:10: no other host has this shape |
| `old-laptop` | Laptop at 1366×768 | 1366×635 | 1 | The smallest host |
| `tv-720` | 720p projector or TV | 1280×720 | 1 | — |
| `proj-4x3` | 4:3 projector | 1024×768 | 1 | Still in schools and offices |
| `tv-4k` | 4K TV at 100 % scaling | 3840×2160 | 1 | The worst case for text size. A 4K TV at 200 % scaling is `tv-1080` |
| `ultrawide` | 21:9 monitor | 2560×947 | 1 | Letterboxing |

### Desktop joiner (a player on a computer)

`win-laptop` and `macbook`, with a desktop user agent. The player views show in the phone column
(§4).

### System bars and safe areas (edge-to-edge)

`index.html` opts the app into edge-to-edge:
- `viewport-fit=cover` lets the page draw under the system bars;
- `apple-mobile-web-app-capable` with a `black-translucent` status bar makes a Home Screen bookmark
  open as a full-screen app.

`PlayerFrame.vue` pads every player page by `env(safe-area-inset-*)`, which keeps its content clear
of those bars (F1, 2026-12-21).
**Three modes,** because a test viewport has no system bars of its own:

| Mode | What the phone does | Test devices | Viewport | Insets (top / bottom) |
|---|---|---|---|---|
| `tab` | A browser tab. The browser keeps its own bars and Samsung's button bar outside the page | All the phones in the table above | As above | 0 / 0 |
| `edge` | Chrome 135+ on Android with **gesture navigation** (the Pixel default, and an option on Samsung). With `viewport-fit=cover`, the page extends under the gesture bar from load ([Chrome's guide](https://developer.chrome.com/docs/css-ui/edge-to-edge)) | `pixel-9-edge`, `galaxy-s24-edge` (gesture mode) | The tab viewport plus the bar: 360×756, 360×700 | 0 / 24 |
| `app` | A Home Screen bookmark on an iPhone: no Safari bars at all. The page runs under the status bar, the notch or Dynamic Island, and the home indicator | `iphone-15-app`, `iphone-x-app`, `iphone-se-app` | The full screen: 393×852, 375×812, 375×667 | 59 / 34, 44 / 34, 20 / 0 |

**How it's emulated:** the `edge` and `app` modes run in Chromium. Chromium's DevTools command
`Emulation.setSafeAreaInsetsOverride` makes `env(safe-area-inset-*)` return the values above, and a
correct page then lays out exactly as it would on the phone. WebKit has no such override.

**How the T2 values were pinned** (2026-12-15):
- `macbook-full` is 1470×919: the Air's default scaled screen, 1470×956, minus the 37 px notch strip.
- `pixel-9-edge` is 360×756: the `Pixel 9` preset's 732 plus the 24 px gesture bar, which the page
  now runs under.
- `galaxy-s24-edge` is 360×700: the S24's 780 px screen minus the status bar (24) and the address
  bar (56). In gesture mode there is no 48 px button bar, and the bottom 24 px is the gesture bar.
- The bottom inset of 24 is the height of Android's gesture navigation bar.

**Samsung's default 3-button bar is left out:** Chrome's guide only describes drawing under the
gesture bar. The button bar stays outside the page, as in `tab` mode.

**Already covered:** iPhone landscape (where the notch is on the side) gets the rotate overlay.

---

## 2. Party sizes and names

### Only finished games are tested (owner decision, 2026-12-14)

**A game is finished when its registry entry no longer has `local_only = true`.** The owner removes
it once the game has been played on real phones (the last step of the `create-minigame-backend`
skill).

**What happens before that:**
- A game being built is steered a lot, so tests written then would keep changing. The suite reads
  the registry and skips `local_only` games.
- Their tests are written once the game is finished.
- **Unscrambled** is `local_only` today, so it isn't in the visual suite.

| Fixture | Players | Where | What it checks |
|---|---|---|---|
| `basic` | 4 | Every finished game (the existing scenarios) | The look of a normal party |
| `crowd` | **16** (HighwayHustle: 12, its maximum) | Every finished game | **Must look good**: every check in §5 |
| `stress` | **32** | Every finished game whose maximum allows it (all except HighwayHustle) | **Must work**: the game ends, everyone gets a placement, nothing leaks or crashes. Backend only, no visual checks |

### The crowd roster

These 16 names are used in this order, so the 12-player HighwayHustle takes the first 12. They cover
the worst cases the name policy (below) allows:

| # | Name | Covers |
|---|---|---|
| 1 | `WWWWWWWWWWWWWWWW` | 16 of the widest Latin letter: the longest name in Kanit |
| 2 | `🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥` | 16 emoji: wider still, and a fallback font |
| 3 | `Maximilian Jr. 3` | 16 with spaces and a dot |
| 4 | `Anne-Sophie vd B` | 16 with a hyphen |
| 5 | `Jérôme Lefèvre` | Accents |
| 6 | `Zoë 🎉` | Mixed text and emoji |
| 7 | `李小龍` | CJK: a fallback font |
| 8 | `محمد` | Right-to-left text in a left-to-right layout |
| 9 | `O'Brien` | An apostrophe |
| 10 | `Ål` | Short, with an accent |
| 11 | `Bo` | Short |
| 12 | `Sam` | — |
| 13 | `Noor` | — |
| 14 | `Daan` | — |
| 15 | `Lotte` | — |
| 16 | `Tim` | — |

**Encoding:**
- Bots carry their plain name, the form a real join stores after decoding its URL (below).
- A replayed player types the plain name into the join form, as a person would. Its join URL carries
  the name percent-encoded (`Zoë 🎉` as `Zo%C3%AB%20%F0%9F%8E%89`), so the encoding, the backend's
  decoding and the "is this row me?" comparison are all exercised.

### Name policy (owner decision, 2026-12-14)

The tests check this policy; the F phases implement it in the join form and the backend.

- **Length:** 1–16 characters after trimming leading and trailing spaces. A character is a Unicode
  code point, so `🔥` counts as 1.
  - The form checks this in code, not with `maxlength`, which counts most emoji as 2.
  - The backend checks the same count on the decoded name.
- **Rejected:**
  - `/ \ ? # %`: they break or change the join URL. `%` also makes `decodeURI` throw;
  - control characters;
  - a name of only spaces.
- **Unique within the party,** compared on the decoded name (an exact match; the host isn't a
  player).
- **Encoding:** the form sends `encodeURIComponent(name)`, and the backend decodes it once, then
  validates. Names travel plain (UTF-8) in every message, and the frontend never decodes them (owner
  decision, 2026-12-21). The tests only check what's displayed: **everyone sees exactly the name the
  player typed.**
- **Display:** a name is shown whole, or truncated with an ellipsis. It's never clipped mid-glyph,
  never pushes its row or box wider, and never wraps onto a line that isn't reserved for it.

---

## 3. Screens

A **screen** is one state of a view. `<role>` is `host` or `player`, and the key comes from the
message that put the screen up:

| Message | Key | Example |
|---|---|---|
| Any PartyPrep message: they are data for one lobby screen | `<role>/lobby` | `player/lobby` |
| A minigame message | `<role>/minigame/<GameStateType>`, plus `/r<round>` once a round game's first round has started | `host/minigame/ShellShuffleRoundResult/r1` |
| A leaderboard message | `<role>/leaderboard/<LeaderboardType>` | `host/leaderboard/LeaderboardInformation` |

- **Round results:** a game may send a view the same `GameStateType` during its round result (the
  `ROUND_RESULT` round stage of `RoundMiniGame`) and outside it: while a round is played, or as its
  final results. They show different screens, so the round result's key gets `/round-result`:
  - `player/minigame/ShellShufflePlayer/r1/round-result` is the "Correct!" screen, and
    `player/minigame/ShellShufflePlayer/r1` is the cups;
  - `host/minigame/LaunchPartyResult/r2/round-result` is the last round's result, and
    `host/minigame/LaunchPartyResult/r2` the final results that follow it.
- **The latest message names the screen.** A data-only message that arrives in the same instant
  takes over the key of what's on screen. memory_mixer's phones get `PlayerSubmitted` right after
  `RoundResult`, so their round result is checked as
  `player/minigame/MemoryMixerPlayerSubmitted/r1/round-result`, and the report lists
  `MemoryMixerRoundResult` as having no checkpoint of its own.
- Host and Join acks, Pause and Connection messages don't change the key.

Each fixture is checked at the last frame of each screen. A screen repeated per round is checked in
round 1 and in the last round.

A player's playing screen is also checked just before that player's first input, in round 1 and the
last round (a game without rounds: before its first input), keyed `<key>/before-input`. At its last
frame the bot has usually answered, so the controls H4 and H8 check are gone. The fixture carries
each bot's input times (owner, 2026-12-18).

### Screens that must account for every player

On these screens, every player in the party must be visible, or reachable, or counted: rule **H3**
(§5). On every other screen, showing a subset is a design choice, and H3 doesn't apply (for example,
the cars on HighwayHustle's road).

In an elimination game (shell_shuffle, memory_mixer, teambased_pong), a round screen lists the
players still in. H3 checks it in round 1, when that is everyone; the last round gets every other
check (owner, 2026-12-18).

| Where | Host | Player |
|---|---|---|
| Lobby | `PartyPreperation.vue` player cards | — |
| Leaderboard | Rows and podium | Rows |
| business_bailout | Final result graph (canvas: hook needed) | — |
| crazy_counting | "Submitted" list, final results | — |
| highway_hustle | Final results (canvas: hook needed) | — |
| launch_party | Round result, final results | — |
| marble_mania | Final results (canvas: hook needed) | — |
| memory_mixer | "Submitted" list, final results | Final results |
| right_on_time | Round results, final results | Final results |
| rps_bracket | The bracket's first round | — |
| shell_shuffle | Round result rows, final podium and the rest | — |
| teambased_pong | Both team rosters (round prep and next teams), final results | — |

A game that gets finished adds its row here, in the same session as its tests.

### Scrolling

- **Phone:** a list may scroll. People scroll phones. A game control may not (H4).
- **Host:** nobody scrolls a TV. A host list that holds players must do one of these:
  - fit;
  - **auto-scroll** (the owner's preferred pattern for a long host list, 2026-12-14);
  - show the first N players plus a "+M more" element that carries `data-overflow-count="M"`.

**The auto-scroll pattern** is one shared component, `AutoScrollList.vue`, that marks its scroll
container `data-auto-scroll`. Its rows stay large, and it runs a cycle (owner, 2026-12-21: a
results screen is up only 3 to 10 s):
1. hold on the first rows for about 1 s;
2. scroll to the bottom within about 3 s, never faster than a readable speed;
3. hold on the last rows for about 1 s;
4. jump back to the top and start again.

When even the readable speed can't reach every row within one pass, the list shows the rows it can
reach and a "+M more" element (`data-overflow-count="M"`) pinned under it. The speed limit is set so
that the 16-player crowd always scrolls through everyone: "+M more" is for very big parties. A
screen that stays up long (the lobby) may slow the cycle down.

A host list in a scroll container that doesn't move by itself is a warning (S6), not a failure
(owner, 2026-12-14). The leaderboard is exempt: its scroll is fine.

---

## 4. Layout per context

| Context | Requirement |
|---|---|
| Host | Fills the viewport at every host size, `old-laptop` (1366×635) up to `tv-4k`. Nothing outside it, nothing clipped |
| Player, portrait | Every screen fits the visible viewport at every phone size down to `zoomed-320` (320×530). Game controls are on screen without scrolling |
| Player, `edge` and `app` modes (§1) | The same as portrait, plus: no control and no text inside the inset bands (under the gesture bar, the status bar, the Dynamic Island or the home indicator). Backgrounds and decoration may fill the bands; that's what edge-to-edge is for |
| Player, all modes | Heights come from the visible viewport (`dvh`, `svh` or the `--vh` variable), never from `vh`/`lvh`. In a real phone browser, `100vh` is the height with the bars *hidden*: while the bars show, the bottom of a `100vh` layout lies behind them. A test viewport has no bars, so this bug can't be seen in a screenshot. H9 checks the CSS instead |
| Player, landscape | A full-screen "rotate your phone" overlay covers the view (owner decision). Under it, the layout isn't checked |
| Player on a tablet, or a desktop joiner | The player view sits in a centred column at most 480 px wide (owner decision). Outside it is only background. On a desktop, the join form and the "Joined!" card count as player views |

Pages without a fixture (checked at every size of their context):
- the host landing page;
- the join form, empty and holding a 16-character name, plus its error states: wrong code, name
  taken, and name too long;
- the "Joined!" card;
- the rotate overlay.

---

## 5. Checks

The suite runs one in-page audit at every checkpoint (§3) and every size of the context (§1).

### Hard: a failure is a NEW failure, unless the known-issues ledger lists it

| Id | Check | Passes when | Applies to |
|---|---|---|---|
| **H1** | Off-screen | No visible element extends more than 1 px past the viewport, unless it sits inside a scroll container whose own box is on-screen. Ignored: elements marked `data-decorative` or `aria-hidden="true"`, and canvas content (H2 handles the canvas box) | Everything |
| **H2** | Silently clipped | No box with `overflow: hidden` or `clip` cuts visible content: a painted box or a text's line box past its edge. Allowed: single-line text with `text-overflow: ellipsis`, `line-clamp`, and a canvas letterboxed inside its container | Everything |
| **H3** | Every player accounted for | Each player's name is one of these: (a) visible and whole (or ellipsized); (b) inside a `data-auto-scroll` container that brings it on screen at some moment before the screen changes (the test runs the fake clock through the screen's remaining time and samples the list), or, for a canvas, a `data-auto-scroll` container whose `data-rendered-names` lists it at some sample (owner, 2026-12-21: business_bailout's result graph pans, then zooms out); (c) inside a scroll container that is the box hiding it, is whole on screen, and can scroll along the axis it cuts; (d) counted by a `data-overflow-count` element on screen. A canvas that draws names exposes `data-rendered-names` (a JSON list) and `data-hidden-count` | The screens in §3 |
| **H4** | Controls reachable | Every enabled button, input and `[role=button]` lies inside the viewport, and `elementFromPoint` at its centre returns it or a child of it | Player views, portrait |
| **H5** | No page errors | No uncaught exception and no `console.error` from load to the end of the replay | Every replay and page |
| **H6** | Rotate overlay | The element marked `data-rotate-overlay` is visible and covers at least 95 % of the viewport | Player, landscape |
| **H7** | Phone column | The union of every visible text, image, canvas and control box is at most 480 px wide and centred within ±8 px | Tablet and desktop joiner |
| **H8** | Safe area | No control (as in H4) and no text box overlaps the mode's inset bands (§1) | Player, `edge` and `app` modes |
| **H9** | Viewport units | No rendered element of a player page gets a height, min/max-height, top or bottom from `vh` or `lvh`, Tailwind's `h-screen`/`min-h-screen` included. Checked on the CSS object model, so a later declaration that overrides it, such as the `--vh` fallback in `main.css`, passes | Player pages, all modes |
| **H10** | Join without the button | Pressing Enter in the name field joins: the keyboard's Go key, for when the on-screen keyboard covers the Join button | The join form |

### Soft: a warning, reported and handed to the reviewer (§6); never a failure

| Id | Warns when | Applies to |
|---|---|---|
| S1 | A control is smaller than 44×44 px (Apple's minimum touch target) | Player, phones |
| S2 | Text is smaller than 12 px | Player, phones |
| S3 | Text is smaller than 16 px at `tv-1080` (unreadable from about 3 m) | Host |
| S4 | The main heading has the same px size at `tv-720` and at `tv-4k`: the layout doesn't scale | Host |
| S5 | Two text boxes overlap | Everything |
| S6 | A host list of players sits in a scroll container that doesn't move by itself (§3) | Host, except the leaderboard |
| S7 | The content's bounding box covers less than 30 % of the screen | `tv-4k` |

### Test hooks the frontend provides

These are a contract, not a fix: each is one attribute, and the visual tests need them to read what
the DOM can't show.

| Hook | Where | Added in |
|---|---|---|
| `data-view="<camelName>/<Host\|Player>"` | `GameManager.vue`'s mounted view, so the driver can wait for a mount | T2 |
| `data-overflow-count="M"` | Any "+M more" element | F, with the element |
| `data-auto-scroll` | The container of the shared auto-scroll component | F, with the component |
| `data-rendered-names='["…"]'` and `data-hidden-count="M"` | The canvas container of every canvas that draws names on a §3 screen (`useRenderedNames`); an animated canvas that brings names on screen over time also carries `data-auto-scroll`, and its list is sampled (H3(b)) | F, per game. Until then, H3 fails there with "no hook" |
| `data-decorative` | Purely decorative elements allowed off-screen (animated backgrounds, confetti) | Only when a triage finds one |
| `data-rotate-overlay` | The rotate overlay | F, with the overlay |

---

## 6. The review rubric

Claude reviews the contact sheets for anything the checks can't measure:
- new failures;
- warnings;
- every screen of the game being worked on.

For each screen it asks:

1. **Readable from about 3 m on the TV?** Names and numbers that matter stand out, and nothing
   important is in small text. Names and results should be at least 24 px at `tv-1080`, the usual
   10-foot UI size.
2. **Nothing cut off or squeezed?** Names whole or ellipsized, rows aligned, nothing overlapping.
3. **Usable with one thumb?** Phone controls are large and in reach, and nothing needs a scroll
   mid-game.
4. **Does every size look intended?** Not a phone view stretched across a desktop, and not a tiny
   island in the middle of a 4K TV.
5. **Consistent with the other games?** Fonts, colours and result layouts.

A reviewer judgement is never turned into a ledger entry or a loosened check on its own. It goes
into the report and to the owner.

---

## 7. Playability budgets

*Added 2026-12-15 in T1. The owner set the budgets from the first measurements.*

**What's measured:**
- **What every client receives** in every backend scenario: `basic` (4 players) and `crowd` (16; 12
  for HighwayHustle).
- **How:** the scenario frame recorder takes the numbers, and `backend/tests/scenario-test.cpp`
  asserts them.
- **Bytes counted:** the largest frame counts every frame, the lobby included. A peak counts the
  minigame and 3 s of the leaderboard, but not the lobby: a scenario's bots all join in one
  instant, which no real party does.
- **Party size:** the budgets are checked at crowd size, not at 32.

| Role | Largest frame | Most bytes in any 1 s |
|---|---|---|
| Host | 8 000 B | 48 000 B |
| Player | 2 000 B | 8 000 B |

**Tick time:**
- A state's tick never takes longer than its own tick interval: it couldn't keep real time.
- It's measured in the tick's CPU time, so time the OS spends running other work doesn't count: a
  busy machine can't fail it. It isn't checked on sanitizer builds, which run several times slower.
- There's no tighter budget, because shared CI runners vary too much (owner, 2026-12-15).

**Measured worst cases in T1:**

| What | Value | Where |
|---|---|---|
| Host, largest frame | 6 560 B | marble_mania's obstacle frame |
| Host, peak | 39 164 B/s | marble_mania_crowd |
| Player, largest frame | 1 432 B | launch_party_crowd's result list |
| Player, peak | 6 560 B/s | right_on_time_crowd |
| Slowest tick | 0.77 ms of a 50 ms interval | shell_shuffle_crowd |

**Not budgeted:** the party's total (the server's egress per party) is reported, not budgeted.
