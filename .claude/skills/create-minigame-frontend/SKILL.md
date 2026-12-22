---
name: create-minigame-frontend
description: "Implement responsive Vue 3 frontend components (HostView + PlayerView) for a new PeopleParty minigame, to the layout rules of docs/ui-requirements.md, and finish them for the visual suite once the owner calls the game finished. Use when: creating minigame frontend components, building host/player views, adding a minigame UI, working on minigame Vue components, or making a minigame's screens fit phones, laptops and TVs."
---

# Create Minigame Frontend

Implement the Vue 3 + TypeScript frontend components for a new PeopleParty minigame — responsive
HostView (big screen) and PlayerView (mobile phone controller), with optional Models, Processor,
and SpriteMap files.

A game is made in two steps (`create-minigame-backend`, "Two steps: build, then finish"):
- **Building** (Steps 1–9): the game is `local_only`, and the owner plays it and steers it. It has
  no scenarios, so the visual suite can't replay it yet.
- **Finishing** (the section "Finishing" below): only once the owner says the game is finished. Its
  scenarios become the visual suite's fixtures, and the `verify-ui` skill checks every screen at
  every device size.

**Build to the layout rules below from the start.** The suite checks them when the game is finished,
and every failure of the game's own views has to be fixed then.

## When to Use

- User asks to create minigame frontend components
- User asks to build host or player views for a game
- User asks to add a minigame UI / Vue components
- User asks to wire a minigame into the frontend

## Layout rules (`docs/ui-requirements.md`)

The spec is `docs/ui-requirements.md`: read §1–§5 before designing a screen. These are the rules
that shape a view, with the check that enforces each one (§5).

**The sizes** (§1, each measured as the area the browser shows with its bars visible):

| Context | From | To |
|---|---|---|
| Player, phone portrait | `zoomed-320` 320×530, `iphone-se` 375×548 (the shortest iPhone) | `galaxy-a55` 480×912 |
| Player, tablet and desktop joiner | `ipad` 656×944, `win-laptop` 1536×731, `macbook` 1470×765 | The app shell puts the view in a column of at most 480 px (F phase) |
| Host | `old-laptop` 1366×635, `proj-4x3` 1024×768, `tv-720` | `tv-1080` (the primary host), `tv-4k` 3840×2160, `ultrawide` 2560×947 |

The party is **16 players** (12 for a game whose maximum is 12). Names are up to 16 characters, and
the crowd roster covers the worst cases: 16 `W`s, 16 emoji, accents, CJK, right-to-left text.

**The host view:**
- **It fits its box at every host size (H1, H2).** The view lives in `GameManager.vue`'s box (`flex-1
  min-h-0` under the header, `overflow-hidden`). Content taller than that box is cut off without a
  scroll, so build the view as a flex column that shrinks (`h-full`, `min-h-0`, `flex-1` for the part
  that takes the rest), and never add fixed offsets (`mt-16`, `m-4` on an `h-full` box).
- **Design it once at 1080p, in rem.** Host pages scale rem with the screen (`host-scale` in
  `main.css`: 16 px at 1920×1080, 32 px at 4K, about 9.4 px at 1366×635), and every host is at
  least 120 × 67.5 rem. So a view that fits 1920×1080 in Tailwind's (rem) sizes fits every host.
  Never size host DOM in px or `vw`; a Pixi canvas letterboxes on its own.
  - Body text is at least 16 px at `tv-1080` (S3), and names and results are at least 24 px there
    (the rubric).
  - The content covers at least 30 % of a `tv-4k` screen (S7).
- **A list of players goes in `AutoScrollList`** (`components/shared/`, spec §3): bounded with
  `flex-1 min-h-0`, it holds about 1 s, scrolls to the bottom within about 3 s and holds again when
  it doesn't fit, and past its readable speed cap it shows "+X more" (`data-overflow-count`). Rows
  stay large. Nobody scrolls a TV, so never a plain scroll container for a host list (S6); a count
  of players not shown at all goes in `MoreCount`.

**The player view:**
- **Every screen fits the visible viewport down to 320×530 (H1, H2).** A list may scroll
  (`NScrollbar`); a game control may not.
- **Every enabled control is on screen and not covered** at every phone size, without scrolling (H4).
  Touch targets are at least 44×44 px (S1), and text is at least 12 px (S2).
- **Heights never come from `vh` or `lvh`**, so no `h-screen` or `min-h-screen` (H9). On a phone,
  `100vh` is the height with the browser bars hidden, so the bottom of the layout sits behind them.
  Use `h-full` inside GameManager, or `dvh`/`svh`/`calc(var(--vh, 1vh) * 100)` if a view needs the
  viewport itself.

**Names, everywhere:**
- **A name is shown whole, or truncated with an ellipsis (H2, H3).** It's never clipped mid-glyph,
  never pushes its row wider, and never wraps onto a line that isn't reserved for it.
- **Use Tailwind's `truncate`** (overflow hidden, `text-overflow: ellipsis`, no wrap) on the name's
  own box, with `min-w-0` on its flex or grid parent.
  - `overflow-hidden` without the ellipsis cuts silently (H2);
  - `overflow-ellipsis` alone does nothing.
- **Names arrive plain** (`x.name() || ''`, exactly as typed; never `decodeURI` one). Compare "is
  this row me?" with `websocketStore.clientName` as a plain string. Render each name with
  `components/shared/PlayerName.vue` (`truncate min-w-0`, `dir="auto"`, a `title`).

**The screens that must account for every player (§3, H3):** the round results, the final results, a
"submitted" list, team rosters.
- Every player's name on them must be visible (or ellipsized), in a scroll container, or counted by a
  `data-overflow-count` element.
- **A canvas that draws names** on such a screen exposes them on its container:
  `data-rendered-names` (a JSON list of the names drawn) and `data-hidden-count` (how many aren't
  drawn, with a "+M more" drawn for them). Write both with `useRenderedNames(containerRef)`
  (`@/composables/useRenderedNames`): a static canvas reports once after drawing, an animated one from
  its render callback. Without that hook, H3 fails with "no hook". Cut a long name with `fitText`
  (`@/composables/pixi`); the hook still lists the full name.
- **An animated canvas that brings names on screen over time** (business_bailout's result graph
  pans, then zooms out) also marks its container `data-auto-scroll`: H3 then samples its
  `data-rendered-names` until the screen changes, as it does a DOM auto-scroll list (H3(b)).

**Not a view's job (the app shell, `PlayerFrame.vue` and `main.css`):**
- the rotate overlay for landscape phones (H6);
- the 480 px phone column (H7);
- the safe-area padding for the gesture bar and the iPhone status bar (H8);
- the page's height from `dvh` (H9).

A view doesn't work around them with its own column, safe-area padding or viewport height: it
fills its GameManager box (`h-full`).

No `console.error` and no uncaught exception, ever (H5).

## Procedure

### Step 1 — Gather Context

Before writing any code, read existing implementations to match established patterns. Read BOTH
`<script>` and `<template>` sections for each.

**Canvas pattern**: every canvas-based minigame now runs on the `@/composables/pixi` layer
(`useGameCanvas`/`createEntityLayer`/`useSnapshotBuffer`/`loadTexture`), and `vue3-pixi` has been
removed from the project (ESLint bans it). `shellShuffle` and `marbleMania` are the primary
references below; the other five canvas games follow the same structure and are good secondary
references for specific techniques.

**Required reading — reference games** (read ALL files in each directory):
- `frontend/src/components/shellShuffle/` — **primary reference for simple/single-entity
  canvases.** Migrated onto `@/composables/pixi` (`useGameCanvas` + `useSnapshotBuffer`, no
  `createEntityLayer`): one shared `Graphics` redrawn on every `invalidate()`, `worldSize`
  letterboxing, HTML overlay positioning synced to `canvas.scale`/`offsetX`/`offsetY` (the
  cup-number labels), `defineExpose({ push })` on the canvas-owning child with a template-ref call
  from `HostView.vue` (fine here — one always-present child, no mount-timing race)
- `frontend/src/components/marbleMania/` — **primary reference for pooled/variable-count
  entities.** Also migrated onto `@/composables/pixi`: three `createEntityLayer` pools across
  z-ordered sub-`Container`s, `canvas.startAnimating()`/`stopAnimating()` for camera easing, and a
  prop + `watch(..., { immediate: true })` pattern (not a template-ref push) for getting live host
  data into the canvas-owning child — the pattern to default to for new minigames, see the
  Responsive Design section below
- `frontend/src/components/highwayHustle/` — sprites set via `loadTexture` (pooled cars and
  obstacles through `createEntityLayer`), `worldSize` letterboxing, joystick input, and a
  results screen whose slot positions are a precomputed constant rather than a side effect of a
  render, its names cut with `fitText` and reported through `useRenderedNames`
- `frontend/src/components/memoryMixer/` — Grid-based layout (non-PixiJS), GridView subcomponent,
  card flipping, host lists of small `NCard` rows in `AutoScrollList` (with a `MoreCount`), an
  `NScrollbar` player list, `sendPlayerAction` inline pattern
- `frontend/src/components/crazyCounting/` — pooled sprite entities with `loadTexture`,
  `worldSize` letterboxing, Models + Processor split

**Recommended reading — additional patterns** (scan files):
- `frontend/src/components/teambasedPong/` — multi-phase `ViewState` (RoundPrep, MiniGame,
  RoundResult, Results), joystick input, **two separate canvas components**
  (`TeambasedPongPrepView.vue`/`TeambasedPongGameView.vue`) because a `useGameCanvas` container
  must exist at mount and can't sit behind a hidden `v-if` branch, and `startAnimating` with
  `dt`-based smoothing (`1 - Math.pow(1 - factor, dt / NETWORK_TICK_MS)`)
- `frontend/src/components/businessBailout/` — self-measuring canvas (neither `size` nor
  `worldSize`), parser pattern, multiple subcomponents, and a time-based replay pan and zoom-out in
  `components/ResultGraph.vue` driven by `startAnimating`, whose `data-auto-scroll` canvas reports
  the labels it shows through `useRenderedNames` (spec H3(b))
- `frontend/src/components/rpsBracket/` — self-measuring canvas for bracket visualization
- `frontend/src/components/unscrambled/` — text-based, Models + Processor pattern (unaffected by
  the PixiJS changes)
- `frontend/src/components/rightOnTime/` — FlipClock subcomponent, Models + Processor, custom
  input sending (unaffected by the PixiJS changes)
- `frontend/src/components/launchParty/` — LightsComponent subcomponent, simple button
  interaction, `<style scoped>` for CSS animations (one of several components that do this — see
  the styling note below; unaffected by the PixiJS changes)

**Required reading — infrastructure**:
- `frontend/src/components/GameManager.vue` — dynamic component loading by `gameName`,
  `width`/`height` from `ResizeObserver`, prop passing, `update()` call forwarding
- `frontend/src/components/introduction/Introduction.vue` — shared Introduction component (props:
  `logoSVG`, `data: IntroductionData`)
- `frontend/src/components/shared/JoystickComponent.vue` — shared joystick (if game uses joystick)
- `frontend/src/components/TimeComponent.vue` — shared time display (prop: `timeLeft`)
- `frontend/src/util/flatbufferMessageBuilder.ts` — `buildMessage(builder, payload, messageType,
  payloadType)` utility
- `frontend/src/util/joystickMessageBuilder.ts` — `sendPlayerAction(gameName, x, y)` and
  `sendPlayerEvent(gameName, event)`
- `frontend/src/util/readPayload.ts` — `readPayload(data, SomePayload)` for typed FlatBuffer
  payload reads (use it instead of calling `data.gamestatepayload(...)` directly)
- `frontend/src/components/MinigameView.ts` — the `MinigameView` interface both views' `update`
  exposes must satisfy
- `frontend/src/stores/confettiStore.ts` — WebSocket store: `sendMessage()`, `clientName`,
  `isHosting`
- `frontend/src/assets/main.css` — global styles, CSS variables, color tokens, `.text-body`/
  `.text-title` responsive classes

### Step 2 — Confirm Prerequisites

Before creating frontend files, verify:
1. FlatBuffer schemas exist in `schemes/minigamedata/{GameName}/` — if not, create them first
   (use the `create-minigame-schemas` skill)
2. Schemas have been built (`npm run build:macos` or platform variant) so that
   `frontend/src/flatbuffers/` contains the generated TypeScript files
3. Read `frontend/src/flatbuffers/messageClass.ts` to find the exact `GameStateType` enum values
   for the new game's payloads
4. Know the `get_camel_case_name()` value from the backend — the frontend directory name MUST
   match this exactly

### Step 3 — Create Directory and Files

**Directory**: `frontend/src/components/{gameName}/` — camelCase, MUST match
`get_camel_case_name()` from backend

**Required files**:

| File | Purpose |
|------|---------|
| `HostView.vue` | Big screen display — rendered on host device |
| `PlayerView.vue` | Mobile phone controller — rendered on player devices |

**Optional files** (based on game complexity):

| File | When to add |
|------|-------------|
| `{GameName}Models.ts` | Game has >2 data shapes or complex nested data |
| `{GameName}Processor.ts` | Parsing logic is non-trivial (vectors, nested tables, many fields) |
| `{GameName}SpriteMap.ts` | Game uses sprite assets with lookup functions |
| Additional `.vue` components | Reusable sub-UI elements (grids, clocks, cards, etc.) |

### Step 4 — Implement Models (if needed)

Define TypeScript interfaces for all data shapes:

```ts
// {GameName}Models.ts

export interface {GameName}HostData {
  time_left: number
  // ... game-specific host fields
}

export interface {GameName}PlayerData {
  // ... per-player state fields
}

export interface {GameName}ResultPair {
  name: string
  placement: number
}

export interface {GameName}Result {
  results: {GameName}ResultPair[]
}
```

Rules:
- Use `interface` for object shapes, not `type`
- `number` for all numeric fields (FlatBuffer bigints wrapped with `Number()`)
- `string` for all text fields (FlatBuffer strings read as `x.name() || ''`)
- Enum values: define a TypeScript `enum` mirroring the FlatBuffer enum

### Step 5 — Implement Processor (if needed)

Parse functions that convert `MiniGamePayloadType` into typed model data:

```ts
// {GameName}Processor.ts
import type { MiniGamePayloadType } from '@/flatbuffers/messageClass'
import { {GameName}HostPayload } from '@/flatbuffers/{generated-file}'
import type { {GameName}HostData } from './{GameName}Models'
import { readPayload } from '@/util/readPayload'

export function parse{GameName}HostPayload(data: MiniGamePayloadType): {GameName}HostData {
  const payload = readPayload(data, {GameName}HostPayload) // typed as {GameName}HostPayload

  return {
    time_left: payload.timeLeft()
    // ... map fields
  }
}
```

Rules:
- Read the payload with `readPayload(data, {GameName}HostPayload)` — never
  `const p: X = data.gamestatepayload(new X())`: the generated accessor returns `any`, so that
  annotation is decorative and a wrong constructor compiles silently. `readPayload` infers the type
  from the constructor and throws if the payload is absent (it doesn't check the discriminator, so
  only call it inside the matching `data.gamestatetype()` case)
- `Number()` wrap ALL FlatBuffer `bigint` fields (timestamps, large counters)
- FlatBuffer string fields return `string | null`: read them as `item.name() || ''`. Names arrive
  plain (the backend decodes the join URL once), so never `decodeURI` one: a `%` would throw
- Iterate vectors with `for (let i = 0; i < payload.xxxLength(); i++)` pattern
- Null-check vector elements: `const item = payload.xxx(i); if (!item) continue` — element
  accessors return `T | null`, and the project compiles with `strict: true`
- Import generated payload classes from `@/flatbuffers/messageClass` (barrel) or from individual
  generated files (both patterns exist in codebase)

### Step 6 — Implement HostView (Big Screen)

This is the **most critical component for visual quality**. The host view displays on screens
ranging from a 1366×635 laptop window to a 4K TV: follow the host rules in "Layout rules" above.

#### Component Structure

```vue
<script lang="ts" setup>
import { ref, computed } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import Introduction from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import { readPayload } from '@/util/readPayload'
import type { MinigameView } from '@/components/MinigameView'

const props = defineProps<{
  width: number
  height: number
}>()

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Results
}

const viewState = ref<ViewState>(ViewState.None)

const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

const payloadData = ref<{GameName}HostData>({
  // ... initial values
})

const results = ref<{GameName}Result>({
  results: []
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.{GameName}Host: {
      viewState.value = ViewState.MiniGame
      payloadData.value = parse{GameName}HostPayload(data)
      break
    }
    case GameStateType.MiniGameIntroduction: {
      viewState.value = ViewState.Introduction
      const introPayload = readPayload(data, MiniGameIntroductionPayload)
      intro.value = {
        title: introPayload.name() || '',
        description: introPayload.instruction() || '',
        time_left: Number(introPayload.timeLeft())
      }
      break
    }
    case GameStateType.{GameName}Result: {
      viewState.value = ViewState.Results
      results.value = parse{GameName}Result(data)
      break
    }
  }
}

defineExpose({ update } satisfies MinigameView)
</script>
```

#### Responsive Design — PixiJS Games

For a new minigame, all canvas rendering goes through the shared composables in
`@/composables/pixi` (`useGameCanvas`, `createEntityLayer`, `useSnapshotBuffer`) — never
`vue3-pixi`, and never a hand-rolled `ResizeObserver`. There is no `<Application>` or `<Graphics
@render>` in this pattern at all; the template is just a plain mount point:

```vue
<template>
  <div ref="containerRef" class="bg-black rounded-lg overflow-hidden flex-1" />
</template>
```

**Simple tier — one shared `Graphics`, redrawn on every update** (see `shellShuffle`):

```ts
import { ref, computed } from 'vue'
import { Graphics } from 'pixi.js'
import { useGameCanvas, useSnapshotBuffer } from '@/composables/pixi'

const containerRef = ref<HTMLElement | null>(null)
const gfx = new Graphics()

const canvas = useGameCanvas({
  container: containerRef,
  worldSize: { width: GAME_MAP_WIDTH, height: GAME_MAP_HEIGHT }, // world units, not pixels
  backgroundColor: 0x1a7a3c,
  backgroundAlpha: 1,
  render: drawScene
})
canvas.root.addChild(gfx)

const buffer = useSnapshotBuffer<{GameName}HostData, {GameName}Hud>(initialSnapshot, {
  invalidate: canvas.invalidate,
  toHud: (d) => ({ /* the handful of fields a DOM overlay needs */ })
})
// toHud(initial) runs synchronously before this line returns — safe non-null assertion.
const hud = computed(() => buffer.hud.value!)

function drawScene() {
  const data = buffer.current
  gfx.clear()
  gfx.rect(0, 0, GAME_MAP_WIDTH, GAME_MAP_HEIGHT).fill(0x1a7a3c)
  // ... draw everything in world units; canvas.root's transform already carries the letterbox scale
}

function push(data: {GameName}HostData) {
  buffer.push(data) // calls canvas.invalidate() internally — no separate invalidate() call needed
}

defineExpose({ push })
```

**Complex tier — pooled, variable-count entities** (see `marbleMania`): use `createEntityLayer`
instead of a `v-for`/`:key`-driven Application recreation. `parent` is usually `canvas.root`, or a
`Container` added under it when you need explicit z-ordering across multiple entity kinds:

```ts
import { Graphics, Container } from 'pixi.js'
import { createEntityLayer } from '@/composables/pixi'

const marblesContainer = new Container()
canvas.root.addChild(marblesContainer) // added in the order you want it to draw relative to siblings

const marbleLayer = createEntityLayer<MarbleEntity, Graphics>(marblesContainer, {
  key: (entity) => entity.id,
  create: () => new Graphics(),
  update: (display, entity) => {
    display.clear()
    display.circle(0, 0, entity.radius).fill(entity.color)
    display.position.set(entity.x, entity.y)
  }
})

function drawScene() {
  marbleLayer.sync(buffer.current.marbles) // full-snapshot diff; missing entities go back to the pool
}
```

Duplicate keys passed to one `sync()` call are dropped (with a `console.warn`), not merged — make
sure entity ids are unique before calling it. `clear()` releases everything to the pool (e.g. on a
phase reset) without destroying; `destroy()` is the final teardown. z-order isn't stable across
recycling by default (reused/new displays always append last) — fine for flat, non-interactive,
≤16-entity games; if a future game needs stable stacking, set `parent.sortableChildren = true` and
give each display object a stable `.zIndex`.

**Getting live data from `HostView.vue` into the canvas-owning child** — default to a prop +
`watch(..., { immediate: true })` in the child, not a template-ref `push()` call from the parent:

```ts
// HostView.vue
const hostData = shallowRef<{GameName}HostData | null>(null)
const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.{GameName}Host: {
      viewState.value = ViewState.MiniGame
      hostData.value = parse{GameName}HostPayload(data)
      break
    }
    // ...
  }
}
```

```vue
<{GameName}GameView :host-data="hostData" />
```

```ts
// {GameName}GameView.vue
const props = defineProps<{ hostData: {GameName}HostData | null }>()
watch(
  () => props.hostData,
  (data) => { if (data) buffer.push(data) },
  { immediate: true }
)
```

**Why**: `update()` typically sets `hostData.value` and flips `viewState.value` in the same
synchronous tick. A template ref into the child isn't populated yet at that point (Vue defers ref
population until after the DOM update), so a `gameViewRef.value?.push(...)` call silently drops
the very first message — a real bug this exact fix shipped for in `marbleMania`. A prop watched
with `{ immediate: true }` doesn't have that race. `shellShuffle`'s simpler template-ref `push()`
call is still valid — it's a single, always-present child with no such race — but don't reach for
it reflexively in new code; default to prop + watch unless you're confident there's no race.

**Sizing modes** — `useGameCanvas` has three (if both `size` and `worldSize` are passed, `size`
wins):
- **`worldSize: { width, height }`** (used by `shellShuffle`, `marbleMania`, `highwayHustle`,
  `teambasedPong`, `crazyCounting` — fixed-aspect worlds whose circles/sprites would warp) — letterboxes
  to that aspect ratio via the container element's own `ResizeObserver`, computing
  `canvas.scale`/`canvas.offsetX`/`canvas.offsetY` for you. Draw in world units inside `render`.
- **`size: () => ({ width, height })`** — "trust the parent" mode (e.g. wiring straight to
  `GameManager`'s own `width`/`height` props) instead of a second, redundant `ResizeObserver`. No
  letterboxing math runs (`scale` stays `1`). This is the direct replacement for the old
  `appSize = Math.min(props.width, props.height)` square-canvas pattern — compute whatever shape
  you need once inside the `size()` callback instead of hand-rolling it.

- **Neither option** (used by `rpsBracket` and `businessBailout`, which have no proportional
  "world") — the same container `ResizeObserver`, but the canvas simply fills the container at
  scale `1`. Letterboxing such a view would only shrink it for no benefit.

No shipped minigame uses `size:` yet — it's a fully supported option, just not exercised by an
example.

**HTML overlays aligned with the canvas** (e.g. shellShuffle's cup-number labels) — read
`canvas.scale.value`, `canvas.offsetX.value`, `canvas.offsetY.value`. These are `ComputedRef`s and
are **not** auto-unwrapped in the template, because `canvas` itself isn't a top-level `ref` —
always write `canvas.scale.value`, never `canvas.scale`.

**Continuous animation** — for frame-rate-independent interpolation that must run every frame
regardless of network cadence (camera easing — see `marbleMania`'s `animateCamera`), call
`canvas.startAnimating((ctx) => { /* ctx.dt is ms since last frame */ })`. This is opt-in on top of
the default invalidate-on-push model. **It is never auto-stopped** — call `canvas.stopAnimating()`
yourself once the interpolation has settled (e.g. on a phase change), or an idle scene keeps
rendering every frame forever for no reason.

**Static one-shot canvas** — a third, simpler tier for a canvas built once and never updated again
(see `MarbleManiaResultsView.vue`): call `useGameCanvas` with a no-op `render: () => {}`, build the
scene once by adding display objects to `canvas.root`, then call `canvas.invalidate()` once. No
`useSnapshotBuffer`/`createEntityLayer` needed.

**Mental test**: "Would this look correct on a 13-inch laptop AND a 65-inch TV?"

#### Responsive Design — Non-PixiJS Games

For games using HTML/Tailwind (no canvas):

- Use relative sizing: `w-full`, `h-full`, `flex`, `grid`, `max-w-*`
- Use responsive text: `text-2xl sm:text-3xl md:text-4xl lg:text-5xl` or the global
  `.text-title`/`.text-body` classes from main.css
- Use `clamp()` via inline `style` when Tailwind can't express dynamic font sizing
- For grid layouts: use CSS grid with `auto-fit` / `auto-fill` and `minmax()`
- **Naive UI is available and expected** for structured UI — use `NCard` for card styling,
  `NScrollbar` for a player page's scrollable list (a host list of players is an `AutoScrollList`;
  see `memoryMixer`, `crazyCounting`, `rightOnTime` for real examples). Prefer it over hand-rolled
  equivalents. Its sizes are rem (`App.vue`'s theme), so a card scales with the host. Naive sets a
  card content's font-size itself: put the text size on a child, or as `!text-2xl` in
  `content-class` (a plain `text-2xl` there loses). A host list's rows are `size="small"` cards with
  `gap-2`, so 16 players fit one auto-scroll pass at 1080p

#### `<style>` blocks

Global convention is Tailwind-only, but `<style scoped>` is a real, accepted exception for
keyframe/CSS animations that Tailwind can't express — it's used in roughly a dozen components
across the codebase, including `launchParty`, `rightOnTime`, `highwayHustle`, `marbleMania`, and
even `teambasedPong` itself. Use it the same way: scoped, animation-only, not for general layout
or color styling (that stays in Tailwind classes).

#### Template Structure

The template MUST switch on `viewState`:

```vue
<template>
  <template v-if="viewState == ViewState.Introduction">
    <Introduction logoSVG="/assets/games/{gameName}/{gameName}Logo.svg" :data="intro" />
  </template>

  <template v-else-if="viewState == ViewState.MiniGame">
    <!-- Game content here -->
  </template>

  <template v-else-if="viewState == ViewState.Results">
    <!-- Results display here -->
  </template>
</template>
```

For multi-round games, add `RoundPrep` and `RoundResult` states between `Introduction` and
`MiniGame`/`Results`.

### Step 7 — Implement PlayerView (Mobile Phone)

The player view is rendered on phones from 320×530 to 480×912 (and in a 480 px column on tablets
and computers). Design mobile-first, to the player rules in "Layout rules" above.

#### Component Structure

```vue
<script lang="ts" setup>
import { ref, computed } from 'vue'
import TimeComponent from '../TimeComponent.vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import { useWebSocketStore } from '@/stores/confettiStore'
import { readPayload } from '@/util/readPayload'
import type { MinigameView } from '@/components/MinigameView'

const websocketStore = useWebSocketStore()

const props = defineProps<{
  width: number
  height: number
}>()

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Results
}

const viewState = ref<ViewState>(ViewState.None)

const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

const payloadData = ref<{GameName}PlayerData>({
  // ... initial values
})

const results = ref<{GameName}Result>({
  results: []
})

const personalResult = computed(() => {
  return results.value.results.find(
    (result) => result.name === websocketStore.clientName
  )
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.{GameName}Player: {
      viewState.value = ViewState.MiniGame
      payloadData.value = parse{GameName}PlayerPayload(data)
      break
    }
    case GameStateType.MiniGameIntroduction: {
      viewState.value = ViewState.Introduction
      const introPayload = readPayload(data, MiniGameIntroductionPayload)
      intro.value = {
        title: introPayload.name() || '',
        description: introPayload.instruction() || '',
        time_left: Number(introPayload.timeLeft())
      }
      break
    }
    case GameStateType.{GameName}Result: {
      viewState.value = ViewState.Results
      results.value = parse{GameName}Result(data)
      break
    }
  }
}

defineExpose({ update } satisfies MinigameView)
</script>
```

#### Sending Player Input

**For joystick-based games** — use the shared joystick utilities:

```ts
import JoystickComponent from '../shared/JoystickComponent.vue'
import { sendPlayerAction, sendPlayerEvent } from '@/util/joystickMessageBuilder'

const move = ({ x, y }: any) => {
  sendPlayerAction('{gameName}', x, y)
}

const stop = () => {
  sendPlayerAction('{gameName}', 0, 0)
}
```

Template:
```vue
<JoystickComponent
  :disabled="false"
  class="no-project-style"
  :size="200"
  base-color="lightgray"
  stick-color="black"
  :throttle="100"
  @move="move"
  @stop="stop"
/>
```

**For button/tap-based games** — build and send the FlatBuffer message inline:

```ts
import * as flatbuffers from 'flatbuffers'
import { buildMessage, buildMiniGamePayload } from '@/util/flatbufferMessageBuilder'
import {
  GameStateType,
  MessageType,
  Payload,
  {GameName}PlayerInputPayload
} from '@/flatbuffers/messageClass'

const sendPlayerInput = (/* action params */) => {
  const builder = new flatbuffers.Builder()

  const playerInput = {GameName}PlayerInputPayload.create{GameName}PlayerInputPayload(
    builder, /* fields */
  )

  // The union tag is derived from the GameStateType. Never call flatc's positional
  // MiniGamePayloadType.createMiniGamePayloadType: its parameters change with every wrapper field.
  const miniGamePayload = buildMiniGamePayload(
    builder,
    '{gameName}',
    GameStateType.{GameName}PlayerInput,
    playerInput
  )

  websocketStore.sendMessage(
    buildMessage(builder, miniGamePayload, MessageType.MiniGame, Payload.MiniGamePayloadType)
  )
}
```

**IMPORTANT**: The game name string passed to `buildMiniGamePayload()` MUST match
`get_camel_case_name()` from the backend.

#### Mobile Responsive Design Rules

- **Buttons**: minimum 44x44px touch target (use `p-4` or larger, `text-2xl`+)
- **Layout**: use `flex flex-col` to stack elements vertically; avoid horizontal scrolling
- **Viewport**: fill the space GameManager gives the view with `h-full`. Never `h-screen`,
  `min-h-screen`, `vh` or `lvh` (H9); if a view needs the viewport's own height, use `dvh` or
  `calc(var(--vh, 1vh) * 100)`
- **Fit**: every screen fits 320×530 with its controls on screen without scrolling (H4); only a list
  may scroll
- **Text**: minimum `text-lg` for body text, `text-2xl`+ for important info, `text-4xl`+ for
  prominent results
- **Joystick**: center with flex, give ample margin (`m-12` or `style="margin: 50px"`)
- **Results**: show personal result prominently (large placement number), with scrollable list
  via `NScrollbar`; names in the list through `PlayerName`
- **Introduction**: use `TimeComponent` and description text, centered with
  `flex flex-col justify-center items-center`

#### Player Introduction Template Pattern

```vue
<template v-if="viewState == ViewState.Introduction">
  <div class="flex flex-col m-2 text-center gap-4 h-full justify-center items-center">
    <div class="w-full flex justify-center px-8">
      <div>
        <TimeComponent :timeLeft="intro.time_left" />
      </div>
    </div>
    <div>
      <div class="w-full h-full mt-16">
        <p class="text-4xl text-white">{{ intro.description }}</p>
      </div>
    </div>
  </div>
</template>
```

#### Player Results Template Pattern

```vue
<template v-else-if="viewState == ViewState.Results">
  <div
    v-if="personalResult"
    class="flex flex-col gap-4 w-full h-full justify-center items-center p-4"
  >
    <div class="text-5xl text-white font-bold mb-4">You placed:</div>
    <div class="text-8xl text-white font-bold mb-6">
      {{ formatOrdinals(personalResult.placement) }}
    </div>
  </div>
</template>
```

#### Ordinal Formatting Helper

Include this in both HostView and PlayerView when displaying placements:

```ts
const pr = new Intl.PluralRules('en-US', { type: 'ordinal' })
const suffixes = new Map([
  ['one', 'st'],
  ['two', 'nd'],
  ['few', 'rd'],
  ['other', 'th']
])
const formatOrdinals = (n: number) => {
  const rule = pr.select(n)
  const suffix = suffixes.get(rule)
  return `${n}${suffix}`
}
```

### Step 8 — Wiring

GameManager.vue dynamically imports components by `gameName` — **no manual case statement or
switch needed**. The import path is:

```ts
`./${name}/${componentName}View.vue`
```

Where `name` is the `minigame()` string from `MiniGamePayloadType` and `componentName` is `'Host'`
or `'Player'`. Confirmed by reading `GameManager.vue` directly — it uses
`defineAsyncComponent(() => import(...))` with this template string and nothing else; there is no
switch/case anywhere in the file.

This means:
- The directory name **MUST** be camelCase matching `get_camel_case_name()` from the backend
- The files **MUST** be named exactly `HostView.vue` and `PlayerView.vue`
- No registration, no import, no edit to `GameManager.vue` — it's automatic via
  `defineAsyncComponent` and dynamic `import()`

### Step 9 — Verify (the build step)

The game is still `local_only`, so the visual suite has no fixtures for it. After implementing,
verify:

1. **Directory name** matches `get_camel_case_name()` from backend exactly (camelCase)
2. **Files** are named `HostView.vue` and `PlayerView.vue` exactly
3. **`defineExpose({ update } satisfies MinigameView)`** is present in both components, and
   `npm run type-check` passes (`strict: true` — this is what enforces the contract)
4. **`GameStateType` enum values** match what's in `frontend/src/flatbuffers/messageClass.ts`
5. **No unscoped `<style>` blocks** — `<style scoped>` is fine for animations, avoid it for
   general layout/color
6. **No semicolons**, single quotes, 2-space indentation
7. **All FlatBuffer bigint fields** wrapped with `Number()`
8. **All FlatBuffer string fields** read as `x.name() || ''` (never `decodeURI`), and every payload
   read through `readPayload(data, SomePayload)`
9. **Game name string** in message builders matches backend `get_camel_case_name()` — run
   `npm run check:minigames` at the repo root (also runs in CI)
10. **Host view scales properly** — check that canvas/layout uses scale factor or relative sizing,
    no hardcoded pixel values
11. **Player view is mobile-friendly** — check touch targets, vertical layout, no horizontal
    scroll
12. **The layout rules** (above) hold by construction:
    - no `h-screen`/`vh`;
    - every name `truncate`d or given room for 16 characters;
    - host player lists that fit 16 or carry a "+M more";
    - canvas names exposed through `data-rendered-names`;
    - controls that fit 320×530.
13. `npm run type-check`, `npm run lint:check` and `npm run format:check` pass in `frontend/`
14. For a canvas game, the matching dev harness route (`CLAUDE.md`, "PixiJS dev harnesses") still
    renders, if the game has one

The owner then plays the game on real phones and a host screen. It stays `local_only` until they
say it's finished.

## Finishing (when the owner says the game is finished)

Finishing is one session, driven by `create-minigame-backend` Part 2 (Steps 12–18). The frontend's
part:

1. **The §3 screens** (Step 16 there): the game's row in `docs/ui-requirements.md` §3 and its
   `H3_SCREENS` rows in `frontend/tests/visual/screens.ts`.
   - Each of those screens must account for every player.
   - A canvas that draws names there gets its `data-rendered-names` and `data-hidden-count` hook.
2. **The visual suite:** follow the **`verify-ui` skill** with
   `npm run test:visual -- --game {key}`. It replays the `basic` (4 players) and `crowd` (16)
   scenarios for the host and three crowd players, at every device size.
   - **Every hard failure of the game's own views is fixed in the views.** A new game's own screens
     never get ledger entries.
   - Only a shared cause can (that skill's "A shared cause"); none is left since the F phases
     (2026-12-21), so a newly finished game normally has no entries.
3. **The rubric:** review every contact sheet of the game with the spec's rubric (§6), and report
   what you find to the owner. Fix what you can in the game's views; what needs the owner's call
   goes in `docs/ui-suggestions.md`.

## Quick Reference — Code Style

| Element | Convention | Example |
|---------|-----------|---------|
| Indentation | 2 spaces (no tabs) | — |
| Semicolons | None | — |
| Quotes | Single | `'hello'` |
| Line width | 100 characters | — |
| Trailing commas | None | — |
| Component files | PascalCase | `HostView.vue`, `PlayerView.vue` |
| Minigame directories | camelCase | `teambasedPong/`, `shellShuffle/` |
| Model files | `{GameName}Models.ts` | `TeambasedPongModels.ts` |
| Processor files | `{GameName}Processor.ts` | `TeambasedPongProcessor.ts` |
| SpriteMap files | `{GameName}SpriteMap.ts` | `HighwayHustleSpriteMap.ts` |
| Interfaces | PascalCase | `TeambasedPongHostData` |
| Variables/functions | camelCase | `payloadData`, `sendPlayerAction` |
| Store composables | `use` + PascalCase + `Store` | `useWebSocketStore` |
| Script setup | Always `<script lang="ts" setup>` | — |
| Section order | `<script>` → `<template>` | `<style scoped>` allowed for animation only |
| Props | `defineProps<{ width: number; height: number }>()` | — |
| Expose | `defineExpose({ update } satisfies MinigameView)` | — |

## Common Pitfalls

- **Directory name mismatch** — must exactly match `get_camel_case_name()` from backend;
  `teambasedPong` not `TeambasedPong` or `teambased_pong`
- **Forgetting `defineExpose({ update } satisfies MinigameView)`** — GameManager calls
  `gameViewRef.value?.update?.(data)`, which silently does nothing without the expose. Use
  `satisfies`, not `defineExpose<MinigameView>(...)` — the generic form narrows the exposed type
  and hides any dev-only `__dev*` hooks spread into the same object from the harness routes
- **Hardcoded pixel values in HostView** — breaks on different screen sizes; draw in world units
  and let `useGameCanvas`'s `worldSize` letterboxing (or its `size:` callback) handle scaling —
  never multiply coordinates by a hand-rolled scale factor
- **Not wrapping FlatBuffer bigints with `Number()`** — causes TypeScript type errors or NaN
  rendering
- **`decodeURI` on a name** — names arrive plain, so it would mangle one with `%XX` in it or throw
  on a lone `%` (the policy rejects `%`, but don't rely on it). Read `x.name() || ''`
- **Annotating a raw `data.gamestatepayload(new X())` call** — the accessor returns `any`, so
  the annotation checks nothing; use `readPayload(data, X)`
- **Using unscoped `<style>` blocks for general styling** — only Tailwind utility classes for
  layout/color; `<style scoped>` is fine, but only for CSS animations
- **Semicolons or double quotes** — Prettier config forbids both
- **Wrong GameStateType enum** — always read `messageClass.ts` after schema build; never guess
  values
- **Importing from individual generated files instead of barrel** — prefer
  `@/flatbuffers/messageClass` for types used in `update()` switch; individual imports are
  acceptable in Processor files
- **Not showing personal result on PlayerView results** — always compute `personalResult` from
  `websocketStore.clientName` and display it prominently
- **Returning a value from `update()`** — the `MinigameView` contract is `=> void`, and
  `GameManager` discards the result; the old `return []` convention is gone
- **Hand-rolling a `ResizeObserver` for canvas sizing** — `useGameCanvas`'s `worldSize`/`size`
  modes already handle this; a second, independent `ResizeObserver` (or a manually computed
  `Math.min(width, height)`) duplicates work it already does and is a sign the composable isn't
  being used
- **Importing from `vue3-pixi`, importing `Application` from `pixi.js`, or writing an
  `<Application>`/`<Graphics @render>` template block** — `vue3-pixi` has been removed and ESLint
  bans both imports outside `src/composables/pixi/`. Canvas code goes through
  `@/composables/pixi` only: a plain `<div ref="containerRef">` mount point plus raw PixiJS display
  objects (`Graphics`/`Sprite`/`Container`/`Text`, imported from `pixi.js`) added imperatively to
  `canvas.root`
- **`Sprite.from(url)` / `Texture.from(url)` for an image that hasn't been loaded** — in Pixi v8
  these only read the asset cache and silently render nothing; use
  `loadTexture(sprite, url, invalidate)` from `@/composables/pixi`
- **Forgetting `canvas.stopAnimating()`** after a `startAnimating()`-driven camera ease or similar
  — it is never auto-stopped, so an idle scene will keep rendering every frame forever
- **Duplicate keys in one `createEntityLayer.sync()` call** — silently dropped with a
  `console.warn`, not merged; make sure your entity list has unique keys before calling `sync()`
- **`h-screen`/`min-h-screen`/`vh` heights in a player view** — the page then sits under the
  phone's browser bars (H9); use `h-full`, or `dvh`/`--vh`
- **A host list sized for 4 players** — the crowd fixture has 16 (and 16-character names): fit
  them at `old-laptop`, or show "+M more" with `data-overflow-count` (H1/H2/H3)
- **`overflow-hidden` on a name without `truncate`** — the name is cut mid-glyph without an
  ellipsis (H2); `overflow-ellipsis` without `overflow-hidden` does nothing
- **A canvas that draws player names without `data-rendered-names`** on a §3 screen — H3 can't
  check it and fails with "no hook"
- **Forgetting Naive UI exists** — for non-canvas result/settings screens, check whether `NCard`/
  `NScrollbar`/etc. already covers what you're about to hand-roll in Tailwind
