// Proves every check on deliberately broken markup (docs/archive/test-infrastructure-plan.md, T3
// verification): each broken page fails exactly its own check, and each allowed pattern of
// docs/ui-requirements.md §5 passes. Runs in Chromium and WebKit (the audit-* projects), with the
// whole suite or alone: npm run test:visual -- --game audit
import { expect, test, type Page } from '@playwright/test'
import { auditAt, collectErrors, enterJoins, type AuditTarget } from './checks'
import type { Context, Device, Insets, Mode } from './devices'

interface Case {
  name: string
  context: Context
  id?: string // a device id, for the checks tied to one (S3 at tv-1080, S4/S7 at tv-4k)
  size?: [number, number]
  mode?: Mode
  insets?: Insets
  names?: string[]
  h3?: boolean
  remaining?: number // H3's auto-scroll sampling window
  html: string
  hard: string[] // exactly the hard checks that fail
  soft?: string[] // exactly the soft checks that warn (default: none)
  message?: RegExp // the failure message of the first hard check
}

const SIZES: Record<Context, [number, number]> = {
  host: [1280, 720],
  phone: [393, 659],
  landscape: [734, 343],
  tablet: [656, 944],
  desktop: [1470, 765]
}

// The app's shell: body is the viewport, fixed, and clips (src/assets/main.css)
const APP_BODY =
  '<style>body { position: fixed; inset: 0; overflow: hidden; height: 100dvh; }</style>'
const BUTTON = '<button style="width: 120px; height: 48px; font-size: 16px">Guess</button>'
const CLEAN = `<main style="display: flex; flex-direction: column; align-items: center; gap: 16px; padding: 16px">
  <h1 style="font-size: 24px; margin: 0">Round 1</h1><p style="margin: 0">Pick a cup</p>${BUTTON}</main>`
// A flip card as vue-flip builds it: two faces in a preserve-3d flipper, the back one turned
const FLIP = `<style>.flipper { position: relative; width: 60px; height: 60px; margin: 16px auto; transform-style: preserve-3d }
  .face { position: absolute; inset: 0; backface-visibility: hidden } .back { transform: rotateY(180deg) }</style>`
const GIF =
  '&quot;data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7&quot;'
const rows = (names: string[], height = 30) =>
  names.map((n) => `<div style="height: ${height}px">${n}</div>`).join('')

const CASES: Case[] = [
  // ---- clean pages ----
  { name: 'clean phone page', context: 'phone', html: CLEAN, hard: [] },
  { name: 'clean phone page in the app shell', context: 'phone', html: APP_BODY + CLEAN, hard: [] },
  { name: 'clean host page', context: 'host', html: APP_BODY + CLEAN, hard: [] },
  {
    name: 'clean column on a tablet',
    context: 'tablet',
    html: `<div style="width: 400px; margin: 40px auto">${CLEAN}</div>`,
    hard: []
  },
  {
    name: 'clean column for a desktop joiner',
    context: 'desktop',
    html: `${APP_BODY}<div style="width: 480px; margin: 40px auto">${CLEAN}</div>`,
    hard: []
  },

  // ---- H1: off-screen ----
  {
    name: 'H1: a box past the right edge',
    context: 'phone',
    html: `${CLEAN}<div style="position: absolute; left: 300px; top: 300px; width: 200px; height: 40px; background: #c00"></div>`,
    hard: ['H1']
  },
  {
    name: 'H1: a box past the edge of the app shell is H1, not H2',
    context: 'phone',
    html: `${APP_BODY}${CLEAN}<div style="position: absolute; left: 300px; top: 300px; width: 200px; height: 40px; background: #c00"></div>`,
    hard: ['H1']
  },
  {
    name: 'H1: text running past the edge',
    context: 'phone',
    html: `${CLEAN}<p style="white-space: nowrap; margin: 0">${'W'.repeat(40)}</p>`,
    hard: ['H1']
  },
  {
    name: 'H1 allowed: content inside a scroll container',
    context: 'phone',
    html: `${CLEAN}<div style="overflow: auto; height: 200px"><div style="height: 900px; background: #eee">tall</div></div>`,
    hard: []
  },
  {
    name: 'H1 allowed: aria-hidden, data-decorative and an empty wrapper',
    context: 'phone',
    html: `${CLEAN}<div aria-hidden="true" style="position: absolute; left: -100px; top: 0; width: 50px; height: 50px; background: red"></div>
      <div data-decorative style="position: absolute; left: 350px; top: 0; width: 200px; height: 50px; background: red"></div>
      <div style="position: absolute; left: 0; top: 0; width: 600px; height: 10px"></div>`,
    hard: []
  },

  // ---- H2: silently clipped ----
  {
    name: 'H2: a clipped list',
    context: 'phone',
    html: `${CLEAN}<div style="height: 100px; overflow: hidden">${rows(['P1', 'P2', 'P3', 'P4', 'P5', 'P6'])}</div>`,
    hard: ['H2']
  },
  {
    name: 'H2 allowed: ellipsis, line-clamp and a letterboxed canvas',
    context: 'phone',
    html: `${CLEAN}<div style="width: 100px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">WWWWWWWWWWWWWWWW</div>
      <div style="width: 120px; display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical; overflow: hidden">one two three four five six seven eight nine ten eleven twelve</div>
      <div style="width: 300px; height: 150px; overflow: hidden"><canvas width="302" height="150" style="width: 302px; height: 150px; display: block"></canvas></div>`,
    hard: []
  },
  {
    // Chromium grows the box's scroll height by the text's content area (WebKit doesn't); the line
    // box fits, so nothing is cut (a check fix of T3)
    name: 'H2 allowed: a tight line-height at the box edge',
    context: 'phone',
    html: `${CLEAN}<div style="height: 120px; overflow: hidden; display: flex; flex-direction: column; justify-content: flex-end">
      <div style="font-size: 48px; line-height: 0.7">8</div></div>`,
    hard: []
  },
  {
    // The outer box overflows by a few unpainted pixels; the rows past its edge are scrolled away
    // inside the inner scroll container, reachable (a check fix of T3: the player leaderboard's
    // NScrollbar)
    name: 'H2 allowed: rows scrolled away in a scroll container inside a clipping box',
    context: 'phone',
    html: `${CLEAN}<div style="height: 100px; overflow: hidden">
      <div style="height: 100%; overflow: auto">${rows(['P1', 'P2', 'P3', 'P4', 'P5', 'P6'])}</div>
      <div style="height: 4px"></div></div>`,
    hard: []
  },
  {
    name: 'H2: a tight line-height whose line box is cut',
    context: 'phone',
    html: `${CLEAN}<div style="height: 20px; overflow: hidden"><div style="font-size: 48px; line-height: 0.7">8</div></div>`,
    hard: ['H2']
  },

  // ---- H3: every player accounted for ----
  {
    name: 'H3: a player missing (Bo is not "Bottom")',
    context: 'host',
    names: ['Ann', 'Bo', 'Sam'],
    h3: true,
    html: `${APP_BODY}<div>${rows(['Ann', 'Sam', 'Bottom'])}</div>`,
    hard: ['H3'],
    message: /1 of 3 players/
  },
  {
    name: 'H3 allowed: names in a scroll container, ellipsized, or in a phone list',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'WWWWWWWWWWWWWWWW'],
    h3: true,
    html: `${APP_BODY}<div style="height: 60px; overflow: auto">${rows(['Ann', 'Bo', 'Cat', 'Dan', 'Eve'])}</div>
      <div style="width: 80px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">WWWWWWWWWWWWWWWW</div>`,
    hard: [],
    soft: ['S6']
  },
  {
    // H3(c) counts the scroll container only when it is the box hiding the name: this one has no
    // bounded height, so it grows with its rows and never scrolls, and the box outside it cuts them
    // (right_on_time's results, a check fix approved by the owner on 2026-12-21). The outer box
    // cuts their line boxes, so H2 fails too.
    name: 'H3: names in a scroll container that never scrolls, cut by a box outside it',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'],
    h3: true,
    html: `${APP_BODY}<div style="height: 60px; overflow: hidden"><div style="overflow: auto">${rows(['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'])}</div></div>`,
    hard: ['H2', 'H3']
  },
  {
    // The scroll container that hides the names is itself cut by the screen's bottom edge, so its
    // last rows can't be scrolled into view (H3(c): the container must be whole on screen). It runs
    // past the screen, so H1 fails too.
    name: 'H3: names in a scroll container that runs past the screen',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'],
    h3: true,
    html: `${APP_BODY}<div style="position: absolute; top: 660px; left: 0; width: 300px; height: 120px; overflow: auto">${rows(['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'])}</div>`,
    hard: ['H1', 'H3'],
    soft: ['S6']
  },
  {
    // Scrolled down: the first names sit above the edge of a bounded scroll container that is whole
    // on screen and can scroll back to them
    name: 'H3 allowed: names scrolled away in a bounded scroll container',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'],
    h3: true,
    html: `${APP_BODY}<div id="list" style="height: 60px; overflow: auto">${rows(['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'])}</div>
      <script>document.getElementById('list').scrollTop = 90</script>`,
    hard: [],
    soft: ['S6']
  },
  {
    // A long name ellipsized by its own box and scrolled away: the scroll brings it back, shown as
    // H3(a) shows an ellipsized name (the player leaderboard's crowd, a check fix of F3)
    name: 'H3 allowed: an ellipsized name scrolled away in a bounded scroll container',
    context: 'phone',
    names: ['Ann', 'Bo', 'Cat', 'WWWWWWWWWWWWWWWW'],
    h3: true,
    html: `${APP_BODY}<div id="list" style="height: 60px; overflow: auto">
      <div style="height: 30px; width: 80px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">WWWWWWWWWWWWWWWW</div>${rows(['Ann', 'Bo', 'Cat'])}</div>
      <script>document.getElementById('list').scrollTop = 60</script>`,
    hard: []
  },
  {
    // A right-to-left name (dir="auto") is ellipsized at its left: its start, the right, is whole
    name: 'H3 allowed: a right-to-left name ellipsized, on screen and scrolled away',
    context: 'phone',
    names: ['محمد عبدالله', 'سارة الحسيني', 'Ann', 'Bo'],
    h3: true,
    html: `${APP_BODY}<div dir="auto" style="width: 60px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">محمد عبدالله</div>
      <div id="list" style="height: 60px; overflow: auto">
      <div dir="auto" style="height: 30px; width: 60px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">سارة الحسيني</div>${rows(['Ann', 'Bo'])}</div>
      <script>document.getElementById('list').scrollTop = 30</script>`,
    hard: []
  },
  {
    // The same name cut by a box that doesn't scroll: the ellipsis alone doesn't make it reachable
    name: "H3: an ellipsized name cut by a box that doesn't scroll",
    context: 'phone',
    names: ['Ann', 'Bo', 'WWWWWWWWWWWWWWWW'],
    h3: true,
    html: `${APP_BODY}<div style="height: 60px; overflow: hidden">${rows(['Ann', 'Bo'])}
      <div style="height: 30px; width: 80px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">WWWWWWWWWWWWWWWW</div></div>`,
    hard: ['H2', 'H3']
  },
  {
    // The name's content area pokes past its truncating box; its line box doesn't (a check fix of T3)
    name: 'H3 allowed: a name in a truncating box with a tight line-height',
    context: 'host',
    names: ['Ann'],
    h3: true,
    html: `${APP_BODY}<div style="width: 200px; font-size: 24px; line-height: 0.8; overflow: hidden; text-overflow: ellipsis; white-space: nowrap">Ann</div>`,
    hard: []
  },
  {
    name: 'H3 allowed: "+2 more"',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan'],
    h3: true,
    html: `${APP_BODY}${rows(['Ann', 'Bo'])}<div data-overflow-count="2">+2 more</div>`,
    hard: []
  },
  {
    name: 'H3: "+1 more" for two missing players',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan'],
    h3: true,
    html: `${APP_BODY}${rows(['Ann', 'Bo'])}<div data-overflow-count="1">+1 more</div>`,
    hard: ['H3']
  },
  {
    name: 'H3 allowed: a canvas with data-rendered-names and data-hidden-count',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat'],
    h3: true,
    html: `${APP_BODY}<div data-rendered-names='["Ann","Bo"]' data-hidden-count="1"><canvas width="400" height="300"></canvas></div>`,
    hard: []
  },
  {
    name: 'H3: names drawn on a canvas without the hook',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat'],
    h3: true,
    html: `${APP_BODY}<div><canvas width="400" height="300"></canvas></div>`,
    hard: ['H3'],
    message: /no hook/
  },
  {
    name: 'H3 allowed: an auto-scroll list brings every name on screen in time',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'],
    h3: true,
    remaining: 4000,
    html: `${APP_BODY}<div id="list" data-auto-scroll style="height: 60px; overflow: hidden">${rows(['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'])}</div>
      <script>setInterval(() => { const l = document.getElementById('list'); l.scrollTop = l.scrollTop + 60 >= l.scrollHeight ? 0 : l.scrollTop + 60 }, 500)</script>`,
    hard: []
  },
  {
    name: 'H3: an auto-scroll list on a screen that ends before it scrolls',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'],
    h3: true,
    remaining: 0,
    html: `${APP_BODY}<div id="list" data-auto-scroll style="height: 60px; overflow: hidden">${rows(['Ann', 'Bo', 'Cat', 'Dan', 'Eve', 'Fay'])}</div>
      <script>setInterval(() => { const l = document.getElementById('list'); l.scrollTop = l.scrollTop + 60 >= l.scrollHeight ? 0 : l.scrollTop + 60 }, 500)</script>`,
    hard: ['H3']
  },

  {
    // H3(b) for a canvas (owner, 2026-12-21): an animated canvas lists the names it draws now
    name: 'H3 allowed: an auto-scrolling canvas draws every name in time',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat'],
    h3: true,
    remaining: 4000,
    html: `${APP_BODY}<div id="graph" data-auto-scroll data-rendered-names='["Ann"]' data-hidden-count="0"><canvas width="400" height="300"></canvas></div>
      <script>let i = 0; const names = ['Ann', 'Bo', 'Cat']; setInterval(() => { i = (i + 1) % 3; document.getElementById('graph').setAttribute('data-rendered-names', JSON.stringify([names[i]])) }, 500)</script>`,
    hard: []
  },
  {
    name: 'H3: an auto-scrolling canvas that never draws a name',
    context: 'host',
    names: ['Ann', 'Bo', 'Cat'],
    h3: true,
    remaining: 4000,
    html: `${APP_BODY}<div id="graph" data-auto-scroll data-rendered-names='["Ann"]' data-hidden-count="0"><canvas width="400" height="300"></canvas></div>
      <script>let i = 0; setInterval(() => { i = 1 - i; document.getElementById('graph').setAttribute('data-rendered-names', JSON.stringify(i ? ['Bo'] : ['Ann'])) }, 500)</script>`,
    hard: ['H3']
  },

  // ---- H4: controls reachable ----
  {
    name: 'H4: a button covered by another element',
    context: 'phone',
    html: `${CLEAN}<div style="position: absolute; left: 0; top: 0; width: 393px; height: 300px; background: rgba(0, 0, 0, 0.5)"></div>`,
    hard: ['H4']
  },
  {
    name: 'H4 (and H1): a button below the fold',
    context: 'phone',
    html: `${CLEAN}<div style="position: absolute; top: 700px; left: 20px">${BUTTON}</div>`,
    hard: ['H1', 'H4']
  },
  {
    // A face turned away isn't painted (a check fix of T3: memory_mixer's vue-flip cells)
    name: "H4 allowed: a button on a flip card's back, turned away",
    context: 'phone',
    html: `${FLIP}${CLEAN}<div class="flipper"><div class="face" style="background: #0a0"></div>
      <div class="face back"><button style="width: 60px; height: 60px; font-size: 16px">?</button></div></div>`,
    hard: []
  },
  {
    name: 'H4 allowed: a flip card turned over, its button face up',
    context: 'phone',
    html: `${FLIP}${CLEAN}<div class="flipper" style="transform: rotateY(180deg)"><div class="face" style="background: #0a0"></div>
      <div class="face back"><button style="width: 60px; height: 60px; font-size: 16px">?</button></div></div>`,
    hard: []
  },
  {
    // The wrapper owns the tap; the button only draws (a check fix of T3: right_on_time's eject button)
    name: 'H4 allowed: a pointer-events: none button inside the wrapper that owns the tap',
    context: 'phone',
    html: `${CLEAN}<div style="display: inline-flex" onclick="void 0">
      <button tabindex="-1" style="pointer-events: none; width: 120px; height: 48px; font-size: 16px">Submit</button></div>`,
    hard: []
  },
  {
    name: 'H4: a pointer-events: none button under an overlay',
    context: 'phone',
    html: `${CLEAN}<div style="position: relative; display: inline-block">
      <button style="pointer-events: none; width: 120px; height: 48px; font-size: 16px">Submit</button>
      <div style="position: absolute; inset: 0; background: rgb(0 0 0 / 0.4)"></div></div>`,
    hard: ['H4']
  },

  // ---- H6: rotate overlay ----
  { name: 'H6: landscape without the overlay', context: 'landscape', html: CLEAN, hard: ['H6'] },
  {
    name: 'H6 allowed: landscape under the overlay',
    context: 'landscape',
    html: `${CLEAN}<div data-rotate-overlay style="position: fixed; inset: 0; background: #000; color: #fff">Rotate your phone</div>`,
    hard: []
  },

  // ---- H7: phone column ----
  {
    name: 'H7: 600 px of content on a tablet',
    context: 'tablet',
    html: `<div style="width: 600px; margin: 40px auto; background: #eee"><p style="white-space: nowrap; margin: 0; width: 600px">${'W'.repeat(30)}</p>${BUTTON}</div>`,
    hard: ['H7']
  },
  {
    // A background-image url() is an image, by the area it draws (a check fix of T3: memory_mixer's
    // icons, 70 % and centred in their cards). A 1×1 data GIF, so nothing is fetched.
    name: 'H7 allowed: a centred grid of background-image icons balances an off-centre label',
    context: 'tablet',
    html: `<div style="width: 300px; margin: 40px auto; display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px">
      ${`<div style="height: 90px; background: url(${GIF}) center / 70% no-repeat"></div>`.repeat(6)}</div>
      <p style="width: 300px; margin: 0 auto; padding-left: 14px; box-sizing: border-box; font-size: 16px">Round 1</p>`,
    hard: []
  },
  {
    // PeoplePartyLogo: a bg-contain logo centred in a full-width box (a check fix of T3)
    name: 'H7 allowed: a contained background image counts by what it draws, not by its box',
    context: 'tablet',
    html: `<div style="height: 100px; margin-top: 40px; background: url(${GIF}) center / contain no-repeat"></div>
      <p style="text-align: center; font-size: 16px">Round 1</p>`,
    hard: []
  },
  {
    // A disabled button is a drawn control box too (a check fix of T3: memory_mixer's taken cells)
    name: 'H7 allowed: a centred row whose right-hand button is disabled',
    context: 'tablet',
    html: `<div style="width: 300px; margin: 40px auto; display: flex; justify-content: space-between">
      <button style="width: 60px; height: 60px; font-size: 16px">A</button>
      <button disabled style="width: 60px; height: 60px; font-size: 16px">?</button></div>`,
    hard: []
  },
  {
    name: 'H7: a column off the centre',
    context: 'desktop',
    html: `${APP_BODY}<div style="width: 400px; margin: 40px 0 0 40px">${CLEAN}</div>`,
    hard: ['H7']
  },

  // ---- H8: safe area ----
  {
    name: 'H8: a button under the gesture bar',
    context: 'phone',
    mode: 'edge',
    size: [360, 756],
    insets: { top: 0, bottom: 24 },
    html: `${CLEAN}<button style="position: fixed; left: 20px; bottom: 0; width: 120px; height: 48px; font-size: 16px">Go</button>`,
    hard: ['H8']
  },
  {
    name: 'H8 allowed: a background under the bars, controls clear of them',
    context: 'phone',
    mode: 'app',
    size: [393, 852],
    insets: { top: 59, bottom: 34 },
    html: `<div style="position: fixed; inset: 0; background: #fc0"></div><div style="position: fixed; top: 59px; bottom: 34px; left: 0; right: 0">${CLEAN}<button style="position: absolute; left: 20px; bottom: 0; width: 120px; height: 48px; font-size: 16px">Go</button></div>`,
    hard: []
  },

  // ---- H9: viewport units ----
  {
    name: 'H9: height 100vh',
    context: 'phone',
    html: `<style>.full { height: 100vh }</style><main class="full">${CLEAN}</main>`,
    hard: ['H9']
  },
  {
    // The child's height follows the vh box but has no vh of its own (a check fix of T3)
    name: 'H9: a vh box flags itself, not the h-full child under it',
    context: 'phone',
    html: `<style>.full { height: 100vh } .fill { height: 100% }</style><main class="full"><div class="fill">${CLEAN}</div></main>`,
    hard: ['H9'],
    message: /^1 element/
  },
  {
    name: 'H9: min-height 100lvh (inline)',
    context: 'phone',
    html: `<main style="min-height: 100lvh">${CLEAN}</main>`,
    hard: ['H9']
  },
  {
    name: 'H9 allowed: 100vh overridden by the --vh fallback, and dvh',
    context: 'phone',
    html: `<style>:root { --vh: 6.59px } .full { height: 100vh } .full { height: calc(var(--vh, 1vh) * 100) } .half { height: 50dvh }</style>
      <main class="full"><div class="half">${CLEAN}</div></main>`,
    hard: []
  },

  // ---- soft checks ----
  {
    name: 'S1, S2: a small button and small text',
    context: 'phone',
    html: `${CLEAN}<p style="font-size: 10px; margin: 0">fine print</p><button style="width: 30px; height: 30px">x</button>`,
    hard: [],
    soft: ['S1', 'S2']
  },
  {
    name: 'S5: overlapping text',
    context: 'phone',
    html: `${CLEAN}<div style="position: relative; height: 40px"><span style="position: absolute; left: 0; top: 0">Overlapping</span><span style="position: absolute; left: 10px; top: 4px">Overlapping</span></div>`,
    hard: [],
    soft: ['S5']
  },
  {
    name: 'S3: small text on the 1080p TV',
    context: 'host',
    id: 'tv-1080',
    size: [1920, 1080],
    html: `${APP_BODY}${CLEAN}<p style="font-size: 14px">small</p>`,
    hard: [],
    soft: ['S3']
  },
  {
    name: 'S7: a tiny island on a 4K TV',
    context: 'host',
    id: 'tv-4k',
    size: [3840, 2160],
    html: `${APP_BODY}<div style="width: 400px; margin: 40px auto">${CLEAN}</div>`,
    hard: [],
    soft: ['S7']
  }
]

async function show(page: Page, html: string) {
  await page.setContent(`<!doctype html><html><head><meta charset="utf-8">
    <style>html, body { margin: 0; font: 16px sans-serif; }</style></head><body>${html}</body></html>`)
}

for (const c of CASES) {
  test(c.name, async ({ page }) => {
    const [width, height] = c.size ?? SIZES[c.context]
    const device: Device = {
      id: c.id ?? `test-${c.context}`,
      width,
      height,
      mode: c.mode ?? 'tab',
      insets: c.insets ?? { top: 0, bottom: 0 },
      context: c.context
    }
    await page.clock.install()
    await page.setViewportSize({ width, height })
    await show(page, c.html)
    const target: AuditTarget = {
      key: `${c.context === 'host' ? 'host' : 'player'}/test`,
      role: c.context === 'host' ? 'host' : 'player',
      names: c.names ?? [],
      h3: c.h3 ?? false,
      remaining: c.remaining ?? 0
    }
    const audit = await auditAt(page, device, target, (ms) => page.clock.runFor(ms))
    const detail = JSON.stringify([...audit.failures, ...audit.warnings], null, 1)
    expect(audit.failures.map((f) => f.check).sort(), detail).toEqual([...c.hard].sort())
    expect(audit.warnings.map((w) => w.check).sort(), detail).toEqual([...(c.soft ?? [])].sort())
    if (c.message) expect(audit.failures[0].message, detail).toMatch(c.message)
  })
}

test('H5: an uncaught exception and a console.error are page errors', async ({ page }) => {
  const errors: string[] = []
  collectErrors(page, (message) => errors.push(message))
  await show(
    page,
    `<script>console.error('logged'); setTimeout(() => { throw new Error('boom') })</script>`
  )
  await expect.poll(() => errors.length).toBe(2)
  expect(errors.join('\n')).toMatch(/console\.error: logged[\s\S]*pageerror: boom/)
})

for (const [name, handler, ok] of [
  ['H10: Enter in the name field joins', `onkeydown="if (event.key === 'Enter') join()"`, true],
  ['H10: a name field that ignores Enter', '', false]
] as const) {
  test(name, async ({ page }) => {
    const opened: string[] = []
    await page.routeWebSocket('**/confetti/**', (ws) => {
      opened.push(new URL(ws.url()).pathname)
      ws.close()
    })
    await show(
      page,
      `<input placeholder="Username" ${handler}><button onclick="join()">Join</button>
      <script>function join() { new WebSocket('ws://localhost:4173/confetti/join/4821/Ann') }</script>`
    )
    const result = await enterJoins(
      page.getByPlaceholder('Username'),
      () => opened.includes('/confetti/join/4821/Ann'),
      () => page.waitForTimeout(300)
    )
    expect(result.ok, result.detail).toBe(ok)
  })
}
