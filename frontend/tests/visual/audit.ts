// The in-page audit of docs/ui-requirements.md §5: the hard checks the DOM can answer (H1–H4, H6–H9)
// and the measurements of the soft ones (S1–S3, S5–S7, and S4's heading size). It runs at every
// checkpoint and device (checks.ts decides which checks apply there).
//
// auditPage is passed to page.evaluate, which sends its source to the page: everything it uses must
// be defined inside it. Only Playwright test code may evaluate it (its Babel transform adds nothing);
// never the tsx-run run.ts or sheets.ts, whose esbuild transform can inject __name() helpers the page
// doesn't have.
import type { CheckId, Offender } from './records'

export interface AuditInput {
  // audit: run `checks`; names: only report which of `names` are visible and whole (H3's
  // auto-scroll sampling)
  mode: 'audit' | 'names'
  checks: CheckId[] // the in-page checks to run
  insets: { top: number; bottom: number } // the safe-area bands (H8)
  names: string[] // every player in the party (H3, S6); empty on a page without a fixture
  maxOffenders: number
  // Natural sizes of the page's CSS background images by url (backgroundImageSizes): H7 and S7
  // count the area such an image draws
  imageSizes: Record<string, [number, number]>
}

// Loads the natural size of every CSS background image on the page (first layer), for the audit's
// H7/S7 content boxes: the audit itself is synchronous. Self-contained, for page.evaluate.
export async function backgroundImageSizes(): Promise<Record<string, [number, number]>> {
  const urls = new Set<string>()
  for (const el of document.querySelectorAll('*')) {
    const url = /url\("?(.*?)"?\)/.exec(getComputedStyle(el).backgroundImage)?.[1]
    if (url) urls.add(url)
  }
  const sizes: Record<string, [number, number]> = {}
  await Promise.all(
    [...urls].map(async (url) => {
      const img = new Image()
      img.src = url
      try {
        await img.decode()
        sizes[url] = [img.naturalWidth, img.naturalHeight]
      } catch {
        // not an image the page could draw: it adds no content box
      }
    })
  )
  return sizes
}

export interface InPageResult {
  check: CheckId
  ok: boolean
  message: string
  offenders: Offender[]
  count: number
}

// H3 before the auto-scroll sampling, which needs the clock (checks.ts finishes it)
export interface H3Scan {
  unresolved: string[] // names not visible and whole, not reachable by scrolling, not on a canvas hook
  autoScroll: string[] // those of them inside a data-auto-scroll container, or all of them while an
  // animated canvas (a data-auto-scroll container with data-rendered-names) is on screen
  counted: number // the data-overflow-count and data-hidden-count on screen
  canvasNoHook: boolean // a canvas is on screen without data-rendered-names
  where: Offender[] // per unresolved name: where it is (its text is the name)
}

export interface AuditOutput {
  results: InPageResult[] // every requested check except H3
  h3: H3Scan | null
  visibleNames: string[] // mode names
  mainHeadingPx: number
}

export function auditPage(input: AuditInput): AuditOutput {
  const vw = window.innerWidth
  const vh = window.innerHeight
  const TOL = 1
  const want = new Set<string>(input.checks)

  interface Rect {
    x: number
    y: number
    r: number
    b: number
  }
  interface Clip {
    el: Element
    x: boolean
    y: boolean
    scroll: boolean // user-scrollable (auto or scroll), not just hidden
    viewport: boolean // the box is the viewport (body, #app): see H1 and H2
  }
  interface TextItem {
    node: Text
    parent: Element
    rects: Rect[]
    clips: Clip[]
    font: number
  }

  // ---- geometry and style helpers ----
  const styles = new Map<Element, CSSStyleDeclaration>()
  const cs = (el: Element) => {
    let s = styles.get(el)
    if (!s) {
      s = getComputedStyle(el)
      styles.set(el, s)
    }
    return s
  }
  const toRect = (d: DOMRect): Rect => ({ x: d.left, y: d.top, r: d.right, b: d.bottom })
  const area = (r: Rect) => Math.max(0, r.r - r.x) * Math.max(0, r.b - r.y)
  const intersect = (a: Rect, b: Rect): Rect | null => {
    const x = Math.max(a.x, b.x)
    const y = Math.max(a.y, b.y)
    const r = Math.min(a.r, b.r)
    const bottom = Math.min(a.b, b.b)
    return r > x && bottom > y ? { x, y, r, b: bottom } : null
  }
  const VIEWPORT: Rect = { x: 0, y: 0, r: vw, b: vh }
  const outside = (r: Rect) => r.x < -TOL || r.y < -TOL || r.r > vw + TOL || r.b > vh + TOL
  const same = (a: Rect, b: Rect) =>
    Math.abs(a.x - b.x) <= TOL &&
    Math.abs(a.y - b.y) <= TOL &&
    Math.abs(a.r - b.r) <= TOL &&
    Math.abs(a.b - b.b) <= TOL
  const out = (r: Rect): [number, number, number, number] => [
    Math.round(r.x),
    Math.round(r.y),
    Math.round(r.r - r.x),
    Math.round(r.b - r.y)
  ]
  const past = (r: Rect) => {
    const sides: string[] = []
    if (r.x < -TOL) sides.push(`${Math.round(-r.x)} px past the left edge`)
    if (r.r > vw + TOL) sides.push(`${Math.round(r.r - vw)} px past the right edge`)
    if (r.y < -TOL) sides.push(`${Math.round(-r.y)} px past the top`)
    if (r.b > vh + TOL) sides.push(`${Math.round(r.b - vh)} px past the bottom`)
    return sides.join(', ')
  }
  const snippet = (text: string | null) =>
    (text ?? '').trim().replace(/\s+/g, ' ').slice(0, 40) || undefined

  const SKIP_TAGS = new Set(['SCRIPT', 'STYLE', 'TEMPLATE', 'NOSCRIPT', 'HEAD', 'META', 'LINK'])
  const excluded = (el: Element) => el.closest('[data-decorative], [aria-hidden="true"]') !== null
  // A face turned away (a flip card's back: backface-visibility hidden under a rotateY(180deg)) is
  // not painted, though checkVisibility says it is. Its accumulated transform maps the z axis
  // backwards (m33 < 0); memoised down the tree, since every element asks.
  const faces = new Map<Element, { m: DOMMatrix | null; away: boolean }>()
  const faceOf = (el: Element): { m: DOMMatrix | null; away: boolean } => {
    let face = faces.get(el)
    if (face) return face
    const up = el.parentElement ? faceOf(el.parentElement) : { m: null, away: false }
    const s = cs(el)
    let m = up.m
    if (s.transform && s.transform !== 'none') {
      const own = new DOMMatrix(s.transform)
      m = m ? m.multiply(own) : own
    }
    face = { m, away: up.away || (s.backfaceVisibility === 'hidden' && m !== null && m.m33 < 0) }
    faces.set(el, face)
    return face
  }
  const shown = (el: Element) => {
    if (faceOf(el).away) return false
    const check = (el as Element & { checkVisibility?: (o: object) => boolean }).checkVisibility
    if (check) return check.call(el, { opacityProperty: true, visibilityProperty: true })
    const s = cs(el)
    return s.display !== 'none' && s.visibility !== 'hidden' && Number(s.opacity) > 0
  }

  const part = (el: Element) => {
    let text = el.tagName.toLowerCase()
    if (el.id) text += `#${el.id}`
    const classes = [...el.classList].slice(0, 3)
    if (classes.length > 0) text += `.${classes.join('.')}`
    return text
  }
  // A short CSS-like path: the element and up to two ancestors. Also the report's cluster signature.
  const pathOf = (el: Element) => {
    const parts: string[] = []
    for (let e: Element | null = el; e && parts.length < 3; e = e.parentElement) {
      parts.unshift(part(e))
      if (e === document.body) break
    }
    return parts.join(' > ')
  }

  // Whether an element paints anything of its own: a "visible element" in H1 and H2 is one that
  // paints, or text; an empty layout wrapper that pokes out shows nothing
  const transparent = (color: string) =>
    color === 'transparent' || /rgba\([^)]*,\s*0\)$/.test(color) || /\/\s*0\)$/.test(color)
  const MEDIA = new Set(['IMG', 'SVG', 'VIDEO', 'CANVAS', 'IFRAME', 'PICTURE', 'OBJECT'])
  const CONTROL_TAGS = new Set(['INPUT', 'BUTTON', 'SELECT', 'TEXTAREA'])
  const paints = (el: Element) => {
    if (MEDIA.has(el.tagName.toUpperCase()) || CONTROL_TAGS.has(el.tagName)) return true
    const s = cs(el)
    if (!transparent(s.backgroundColor) || s.backgroundImage !== 'none') return true
    if (s.boxShadow !== 'none') return true
    for (const side of ['Top', 'Right', 'Bottom', 'Left'] as const) {
      const width = parseFloat(s.getPropertyValue(`border-${side.toLowerCase()}-width`))
      const style = s.getPropertyValue(`border-${side.toLowerCase()}-style`)
      const color = s.getPropertyValue(`border-${side.toLowerCase()}-color`)
      if (width > 0 && style !== 'none' && style !== 'hidden' && !transparent(color)) return true
    }
    return false
  }

  // ---- clipping: which boxes clip an element, along its containing-block chain ----
  const fixedContainer = (s: CSSStyleDeclaration) =>
    s.transform !== 'none' ||
    s.perspective !== 'none' ||
    s.filter !== 'none' ||
    (s.getPropertyValue('backdrop-filter') || 'none') !== 'none' ||
    /paint|layout|strict|content/.test(s.contain || '') ||
    /transform|perspective|filter/.test(s.willChange || '')
  const clipCache = new Map<Element, Clip | null>()
  const clipOf = (el: Element): Clip | null => {
    if (clipCache.has(el)) return clipCache.get(el) ?? null
    const s = cs(el)
    let clip: Clip | null = null
    const applies = s.display !== 'inline' && s.display !== 'contents'
    if (applies && (s.overflowX !== 'visible' || s.overflowY !== 'visible')) {
      const scrollable = (v: string) => v === 'auto' || v === 'scroll'
      const b = toRect(el.getBoundingClientRect())
      clip = {
        el,
        x: s.overflowX !== 'visible',
        y: s.overflowY !== 'visible',
        scroll: scrollable(s.overflowX) || scrollable(s.overflowY),
        viewport: same(b, VIEWPORT)
      }
    }
    clipCache.set(el, clip)
    return clip
  }
  // The clips of an element's own box (and, with includeSelf, of its content)
  const clipsOf = (el: Element, includeSelf: boolean): Clip[] => {
    const clips: Clip[] = []
    if (includeSelf) {
      const own = clipOf(el)
      if (own) clips.push(own)
    }
    let position = cs(el).position
    for (let a = el.parentElement; a; a = a.parentElement) {
      const s = cs(a)
      const contains =
        position === 'fixed'
          ? fixedContainer(s)
          : position === 'absolute'
            ? s.position !== 'static' || fixedContainer(s)
            : true
      if (!contains) continue
      const clip = clipOf(a)
      if (clip) clips.push(clip)
      position = s.position
    }
    return clips
  }
  const boxCache = new Map<Element, Rect>()
  // The padding box a clip cuts at, in viewport px (scaled like the element, if transformed)
  const clientBox = (el: Element): Rect => {
    const cached = boxCache.get(el)
    if (cached) return cached
    const b = el.getBoundingClientRect()
    const html = el as HTMLElement
    const sx = html.offsetWidth > 0 ? b.width / html.offsetWidth : 1
    const sy = html.offsetHeight > 0 ? b.height / html.offsetHeight : 1
    const x = b.left + el.clientLeft * sx
    const y = b.top + el.clientTop * sy
    const box = { x, y, r: x + el.clientWidth * sx, b: y + el.clientHeight * sy }
    boxCache.set(el, box)
    return box
  }
  // The part of `rect` its clips let through; null when nothing shows
  const clipRect = (rect: Rect, clips: Clip[], skipViewport: boolean): Rect | null => {
    let r = rect
    for (const clip of clips) {
      if (skipViewport && clip.viewport) continue
      const box = clientBox(clip.el)
      r = {
        x: clip.x ? Math.max(r.x, box.x) : r.x,
        r: clip.x ? Math.min(r.r, box.r) : r.r,
        y: clip.y ? Math.max(r.y, box.y) : r.y,
        b: clip.y ? Math.min(r.b, box.b) : r.b
      }
      if (r.r <= r.x || r.b <= r.y) return null
    }
    return r
  }

  // ---- the page's visible elements, text and controls ----
  const root = document.body
  const all: Element[] = root ? [document.documentElement, root, ...root.querySelectorAll('*')] : []
  const elements = all.filter(
    (el) =>
      !SKIP_TAGS.has(el.tagName.toUpperCase()) &&
      !(el.parentElement?.closest('svg') ?? null) &&
      shown(el) &&
      !excluded(el)
  )

  // A text range's rect is the font's content area (ascent + descent: 1.5 em in Kanit), taller than
  // a tight line-height such as Tailwind's text-5xl (1). The line box is what layout keeps inside its
  // box (CSS 2 §10.8.1: the half-leading goes equally above and below), so a text is judged by it.
  const lineBoxes = (rects: Rect[], parent: Element): Rect[] => {
    const lh = parseFloat(cs(parent).lineHeight) // px in both engines; NaN for normal
    if (!Number.isFinite(lh)) return rects
    return rects.map((r) => {
      const cut = (r.b - r.y - lh) / 2
      return cut > 0.5 ? { ...r, y: r.y + cut, b: r.b - cut } : r
    })
  }

  const texts: TextItem[] = []
  if (root) {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT)
    for (let n = walker.nextNode(); n; n = walker.nextNode()) {
      const node = n as Text
      const parent = node.parentElement
      if (!parent || !node.data.trim() || SKIP_TAGS.has(parent.tagName.toUpperCase())) continue
      if (!shown(parent) || excluded(parent)) continue
      const range = document.createRange()
      range.selectNodeContents(node)
      const rects = lineBoxes(
        [...range.getClientRects()].map(toRect).filter((r) => area(r) > 0),
        parent
      )
      if (rects.length === 0) continue
      texts.push({
        node,
        parent,
        rects,
        clips: clipsOf(parent, true),
        font: parseFloat(cs(parent).fontSize)
      })
    }
  }
  const visibleTextRects = (t: TextItem) =>
    t.rects.map((r) => clipRect(r, t.clips, false)).filter((r): r is Rect => r !== null)

  const CONTROL = 'button, input:not([type="hidden"]), [role="button"]'
  const controls = [...document.querySelectorAll(CONTROL)].filter(
    (el) =>
      shown(el) &&
      !excluded(el) &&
      !(el as HTMLButtonElement).disabled &&
      el.getAttribute('aria-disabled') !== 'true' &&
      area(toRect(el.getBoundingClientRect())) > 0
  )

  // ---- H3's name matching (also the names mode and S6) ----
  const escapeRe = (text: string) => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')
  type NameState = 'visible' | 'scroll' | 'auto' | 'hidden' | 'absent'
  const RANK: Record<NameState, number> = { visible: 4, scroll: 3, auto: 2, hidden: 1, absent: 0 }
  // H3(c): a name not visible and whole is reachable only through the box that hides it. For each
  // of its line boxes not shown whole, the innermost clip that cuts it must be a scroll container
  // that is itself whole on screen (no clip outside it and no screen edge cuts its box) and can
  // scroll along each axis it cuts (its scroll size exceeds its client size). A scroll container
  // that grows with its rows never scrolls: a name it holds that a box further out cuts is hidden
  // (owner, 2026-12-21).
  const userScrollable = (v: string) => v === 'auto' || v === 'scroll'
  // An ellipsis cuts a text at its end: the right in a left-to-right box, the left in a right-to-left
  // one (an Arabic or Hebrew name in a dir="auto" box). Its start side must be shown whole
  const startShown = (box: Element, shown: Rect, full: Rect) =>
    cs(box).direction === 'rtl'
      ? Math.abs(shown.r - full.r) <= TOL
      : Math.abs(shown.x - full.x) <= TOL
  const reachableByScroll = (rects: Rect[], clips: Clip[]): boolean =>
    rects.length > 0 &&
    rects.every((r) => {
      const v = clipRect(r, clips, false)
      if (v && same(v, r) && !outside(v)) return true
      for (let i = 0; i < clips.length; i++) {
        const inner = clipRect(r, clips.slice(0, i), false)
        if (!inner) return false
        const clip = clips[i]
        const box = clientBox(clip.el)
        const cutX = clip.x && (inner.x < box.x - TOL || inner.r > box.r + TOL)
        const cutY = clip.y && (inner.y < box.y - TOL || inner.b > box.b + TOL)
        if (!cutX && !cutY) continue
        // Ellipsized: its own text-overflow box cuts it at the end only, which shows it (as above)
        if (
          !cutY &&
          cs(clip.el).textOverflow === 'ellipsis' &&
          startShown(clip.el, inner, r) &&
          (cs(clip.el).direction === 'rtl' ? inner.r <= box.r + TOL : inner.x >= box.x - TOL)
        )
          continue
        // The box that hides it: it must be a scroll container, whole on screen, that scrolls
        if (!clip.scroll) return false
        const shown = clipRect(box, clips.slice(i + 1), false)
        if (!shown || !same(shown, box) || outside(box)) return false
        const s = cs(clip.el)
        if (
          cutX &&
          !(userScrollable(s.overflowX) && clip.el.scrollWidth > clip.el.clientWidth + TOL)
        )
          return false
        if (
          cutY &&
          !(userScrollable(s.overflowY) && clip.el.scrollHeight > clip.el.clientHeight + TOL)
        )
          return false
        return true
      }
      // Past the screen with no box clipping it: nothing to scroll
      return false
    })
  const scanName = (name: string): { state: NameState; where: Element | null } => {
    const pattern = new RegExp(`(?<![\\p{L}\\p{N}])${escapeRe(name)}(?![\\p{L}\\p{N}])`, 'gu')
    let best: { state: NameState; where: Element | null } = { state: 'absent', where: null }
    for (const t of texts) {
      for (const match of t.node.data.matchAll(pattern)) {
        const range = document.createRange()
        range.setStart(t.node, match.index ?? 0)
        range.setEnd(t.node, (match.index ?? 0) + match[0].length)
        const rects = lineBoxes(
          [...range.getClientRects()].map(toRect).filter((r) => area(r) > 0),
          t.parent
        )
        let state: NameState = 'hidden'
        const ellipsis = t.clips.find((c) => c.x && cs(c.el).textOverflow === 'ellipsis')
        const whole =
          rects.length > 0 &&
          rects.every((r) => {
            const v = clipRect(r, t.clips, false)
            if (!v || outside(v)) return false
            if (same(v, r)) return true
            // Ellipsized: cut at the end only, by a text-overflow: ellipsis box
            return (
              !!ellipsis &&
              startShown(ellipsis.el, v, r) &&
              Math.abs(v.y - r.y) <= TOL &&
              Math.abs(v.b - r.b) <= TOL
            )
          })
        if (whole) state = 'visible'
        else if (reachableByScroll(rects, t.clips)) state = 'scroll'
        else if (t.parent.closest('[data-auto-scroll]')) state = 'auto'
        if (RANK[state] > RANK[best.state]) best = { state, where: t.parent }
        if (best.state === 'visible') return best
      }
    }
    return best
  }

  // The names an animated canvas draws now: a shown [data-auto-scroll][data-rendered-names] container
  // (H3(b) for a canvas, owner 2026-12-21), whose list H3 samples until the screen changes
  const animatedCanvasNames = (): Set<string> => {
    const drawn = new Set<string>()
    for (const hook of document.querySelectorAll('[data-auto-scroll][data-rendered-names]')) {
      if (!shown(hook)) continue
      try {
        const list: unknown = JSON.parse(hook.getAttribute('data-rendered-names') ?? '[]')
        if (Array.isArray(list)) for (const name of list) drawn.add(String(name))
      } catch {
        // a malformed hook draws no names
      }
    }
    return drawn
  }

  if (input.mode === 'names') {
    const drawn = animatedCanvasNames()
    return {
      results: [],
      h3: null,
      visibleNames: input.names.filter(
        (name) => drawn.has(name) || scanName(name).state === 'visible'
      ),
      mainHeadingPx: 0
    }
  }

  const results: InPageResult[] = []
  const report = (check: CheckId, offenders: Offender[], message: string) => {
    results.push({
      check,
      ok: offenders.length === 0,
      message: offenders.length === 0 ? '' : message,
      offenders: offenders.slice(0, input.maxOffenders),
      count: offenders.length
    })
  }
  // Offenders are reported at the outermost element: its descendants say the same thing
  const outermost = () => {
    const flagged = new Set<Element>()
    return {
      covered(el: Element) {
        for (let a: Element | null = el; a; a = a.parentElement) if (flagged.has(a)) return true
        return false
      },
      add(el: Element) {
        flagged.add(el)
      }
    }
  }

  // ---- H1: off-screen ----
  if (want.has('H1')) {
    const offenders: Offender[] = []
    const seen = outermost()
    for (const el of elements) {
      if (el === document.documentElement || el === root || el.tagName === 'CANVAS') continue
      if (!paints(el)) continue
      const b = toRect(el.getBoundingClientRect())
      if (area(b) === 0) continue
      const v = clipRect(b, clipsOf(el, false), true)
      if (!v || !outside(v)) continue
      if (!seen.covered(el))
        offenders.push({
          path: pathOf(el),
          rect: out(v),
          text: snippet(el.textContent),
          detail: past(v)
        })
      seen.add(el)
    }
    for (const t of texts) {
      if (seen.covered(t.parent)) continue
      const v = t.rects.map((r) => clipRect(r, t.clips, true)).find((r) => r !== null && outside(r))
      if (!v) continue
      offenders.push({
        path: `${pathOf(t.parent)} ::text`,
        rect: out(v),
        text: snippet(t.node.data),
        detail: past(v)
      })
      seen.add(t.parent)
    }
    report('H1', offenders, `${offenders.length} element(s) past the viewport`)
  }

  // ---- H2: silently clipped ----
  if (want.has('H2')) {
    const offenders: Offender[] = []
    for (const el of elements) {
      const clip = clipOf(el)
      if (!clip || clip.scroll || clip.viewport || el.tagName === 'CANVAS') continue
      // The shared auto-scroll list (§3) clips by design: it brings every row on screen in turn
      if (el.hasAttribute('data-auto-scroll')) continue
      const s = cs(el)
      let overX = clip.x && el.scrollWidth > el.clientWidth + TOL
      let overY = clip.y && el.scrollHeight > el.clientHeight + TOL
      if (overX && s.textOverflow === 'ellipsis') overX = false
      const clamp = s.getPropertyValue('-webkit-line-clamp') || s.getPropertyValue('line-clamp')
      if (overY && clamp && clamp !== 'none') overY = false
      if (!overX && !overY) continue

      const box = clientBox(el)
      const pokes = (r: Rect) =>
        (overX && (r.x < box.x - TOL || r.r > box.r + TOL)) ||
        (overY && (r.y < box.y - TOL || r.b > box.b + TOL))
      // What reaches this box's edge: the part left by the boxes that clip first, inside it. A row
      // scrolled away inside an inner scroll container is that container's (reachable) content, not
      // content this box hides (the player leaderboard's NScrollbar).
      const reaching = (rect: Rect, clips: Clip[]): Rect | null => {
        const at = clips.findIndex((c) => c.el === el)
        return at < 0 ? null : clipRect(rect, clips.slice(0, at), false)
      }
      const hidden: { path: string; canvas: boolean; text?: string }[] = []
      const seen = outermost()
      for (const d of el.querySelectorAll('*')) {
        if (!shown(d) || excluded(d) || seen.covered(d) || !paints(d)) continue
        const b = toRect(d.getBoundingClientRect())
        if (area(b) === 0 || !pokes(b)) continue
        const r = reaching(b, clipsOf(d, false))
        if (!r || !pokes(r)) continue
        seen.add(d)
        hidden.push({
          path: pathOf(d),
          canvas: d.tagName === 'CANVAS',
          text: snippet(d.textContent)
        })
      }
      for (const t of texts) {
        if (!el.contains(t.node) || seen.covered(t.parent)) continue
        if (
          !t.rects.some((rect) => {
            const r = reaching(rect, t.clips)
            return r !== null && pokes(r)
          })
        )
          continue
        seen.add(t.parent)
        hidden.push({
          path: `${pathOf(t.parent)} ::text`,
          canvas: false,
          text: snippet(t.node.data)
        })
      }
      // The scroll size alone over-reports: Chromium counts a text's whole content area as scrollable
      // overflow (WebKit doesn't), so a tight line-height at the box's edge, or a margin, grows it
      // with nothing cut. The box fails only when visible content (a painted box, a text's line box)
      // lies past its edge.
      if (hidden.length === 0) continue
      // A canvas letterboxed in its container may overhang it by a rounding pixel or a margin
      if (hidden.every((h) => h.canvas)) continue
      const axes = [overX ? 'width' : '', overY ? 'height' : ''].filter(Boolean).join(' and ')
      offenders.push({
        path: pathOf(el),
        rect: out(toRect(el.getBoundingClientRect())),
        text: hidden[0].text ?? snippet(el.textContent),
        detail: `hides ${axes} of ${hidden.length} item(s), first ${hidden[0].path}`
      })
    }
    report('H2', offenders, `${offenders.length} box(es) hide content without a scroll`)
  }

  // ---- H3: every player accounted for ----
  let h3: H3Scan | null = null
  if (want.has('H3')) {
    const rendered = new Set<string>()
    let counted = 0
    for (const hook of document.querySelectorAll('[data-rendered-names]')) {
      if (!shown(hook)) continue
      try {
        const list: unknown = JSON.parse(hook.getAttribute('data-rendered-names') ?? '[]')
        if (Array.isArray(list)) for (const name of list) rendered.add(String(name))
      } catch {
        // a malformed hook counts no names
      }
      counted += Number(hook.getAttribute('data-hidden-count') ?? 0) || 0
    }
    for (const counter of document.querySelectorAll('[data-overflow-count]')) {
      if (!shown(counter) || excluded(counter)) continue
      const v = clipRect(toRect(counter.getBoundingClientRect()), clipsOf(counter, false), false)
      if (!v || outside(v)) continue
      counted += Number(counter.getAttribute('data-overflow-count')) || 0
    }
    const canvasNoHook = [...document.querySelectorAll('canvas')].some((canvas) => {
      if (!shown(canvas) || canvas.closest('[data-rendered-names]')) return false
      const v = clipRect(toRect(canvas.getBoundingClientRect()), clipsOf(canvas, false), false)
      return v !== null && area(intersect(v, VIEWPORT) ?? { x: 0, y: 0, r: 0, b: 0 }) > 2500
    })
    // An animated canvas may draw a name later: every name still missing is sampled (H3(b))
    const animatedCanvas = [
      ...document.querySelectorAll('[data-auto-scroll][data-rendered-names]')
    ].some((hook) => shown(hook))
    const unresolved: string[] = []
    const autoScroll: string[] = []
    const where: Offender[] = []
    for (const name of input.names) {
      if (rendered.has(name)) continue
      const { state, where: at } = scanName(name)
      if (state === 'visible' || state === 'scroll') continue
      unresolved.push(name)
      if (state === 'auto' || animatedCanvas) autoScroll.push(name)
      const inDom = (root?.textContent ?? '').includes(name)
      where.push({
        path: at ? pathOf(at) : inDom ? '(in the DOM, not shown)' : '(not rendered)',
        rect: at ? out(toRect(at.getBoundingClientRect())) : undefined,
        text: name,
        detail:
          state === 'auto'
            ? 'in an auto-scroll list, not on screen yet'
            : animatedCanvas
              ? 'not drawn on the auto-scrolling canvas yet'
              : state === 'hidden'
                ? 'clipped or off-screen'
                : undefined
      })
    }
    h3 = { unresolved, autoScroll, counted, canvasNoHook, where }
  }

  // ---- H4: controls reachable ----
  if (want.has('H4')) {
    const offenders: Offender[] = []
    for (const el of controls) {
      const b = toRect(el.getBoundingClientRect())
      let detail = ''
      if (outside(b)) detail = `not inside the viewport: ${past(b)}`
      else {
        const hit = document.elementFromPoint((b.x + b.r) / 2, (b.y + b.b) / 2)
        // A control with pointer-events: none only draws: the tap goes through to the ancestor
        // that owns it (right_on_time's eject-button-hit-area), which is then what must be on top
        const owner =
          cs(el).pointerEvents === 'none' &&
          hit !== null &&
          hit !== root &&
          hit !== document.documentElement &&
          hit.contains(el)
        if (!hit || !(hit === el || el.contains(hit) || owner)) {
          detail = `its centre is covered by ${hit ? pathOf(hit) : 'nothing (clipped)'}`
        }
      }
      if (detail)
        offenders.push({
          path: pathOf(el),
          rect: out(b),
          text: snippet(el.textContent) ?? (el as HTMLInputElement).placeholder,
          detail
        })
    }
    report('H4', offenders, `${offenders.length} control(s) not reachable`)
  }

  // ---- H6: rotate overlay ----
  if (want.has('H6')) {
    const overlay = document.querySelector('[data-rotate-overlay]')
    let detail = ''
    if (!overlay) detail = 'no [data-rotate-overlay] element'
    else if (!shown(overlay)) detail = '[data-rotate-overlay] is not shown'
    else {
      const v = intersect(toRect(overlay.getBoundingClientRect()), VIEWPORT)
      const share = v ? area(v) / (vw * vh) : 0
      if (share < 0.95)
        detail = `[data-rotate-overlay] covers ${Math.round(share * 100)} % of the viewport`
    }
    report(
      'H6',
      detail ? [{ path: overlay ? pathOf(overlay) : '(no overlay)', detail }] : [],
      'no rotate overlay covering the landscape viewport'
    )
  }

  // ---- the content's boxes: visible text, images, canvases and controls (H7, S7) ----
  const content: { rect: Rect; path: string }[] = []
  if (want.has('H7') || want.has('S7')) {
    for (const t of texts) {
      for (const r of visibleTextRects(t))
        content.push({ rect: r, path: `${pathOf(t.parent)} ::text` })
    }
    // An image is also a CSS background-image url(): memory_mixer's icons and the logo are drawn
    // that way. Its box is the area it draws (background-size and -position, first layer), not the
    // element's: PeoplePartyLogo's bg-contain logo is centred in a wider box. One as big as half the
    // screen is a backdrop, not content.
    const drawn = (el: Element): Rect | null => {
      const s = cs(el)
      const url = /url\("?(.*?)"?\)/.exec(s.backgroundImage)?.[1]
      if (!url) return null
      const box = clientBox(el)
      const bw = box.r - box.x
      const bh = box.b - box.y
      const natural = input.imageSizes[url]
      if (!natural) return null
      const [nw, nh] = natural
      if (s.backgroundRepeat.split(',')[0].trim() !== 'no-repeat' || nw === 0 || nh === 0)
        return box
      const size = s.backgroundSize.split(',')[0].trim()
      let w: number
      let h: number
      if (size === 'contain' || size === 'cover') {
        const k = (size === 'contain' ? Math.min : Math.max)(bw / nw, bh / nh)
        w = nw * k
        h = nh * k
      } else {
        const [a, b = 'auto'] = size.split(/\s+/)
        const len = (v: string, full: number) =>
          v === 'auto' ? NaN : v.endsWith('%') ? (parseFloat(v) / 100) * full : parseFloat(v)
        w = len(a, bw)
        h = len(b, bh)
        if (Number.isNaN(w) && Number.isNaN(h)) [w, h] = [nw, nh]
        else if (Number.isNaN(w)) w = (h * nw) / nh
        else if (Number.isNaN(h)) h = (w * nh) / nw
      }
      const at = (v: string, free: number) => {
        const n = v.endsWith('%') ? (parseFloat(v) / 100) * free : parseFloat(v)
        return Number.isFinite(n) ? n : 0
      }
      const x = box.x + at(s.backgroundPositionX.split(',')[0].trim(), bw - w)
      const y = box.y + at(s.backgroundPositionY.split(',')[0].trim(), bh - h)
      return intersect({ x, y, r: x + w, b: y + h }, box)
    }
    for (const el of elements) {
      // Every control box, a disabled one too: it's drawn (memory_mixer's taken cells)
      const media = MEDIA.has(el.tagName.toUpperCase()) || el.matches(CONTROL)
      const rect = media ? toRect(el.getBoundingClientRect()) : drawn(el)
      if (!rect) continue
      const v = clipRect(rect, clipsOf(el, false), false)
      if (!v || area(v) === 0 || (!media && area(v) >= 0.5 * vw * vh)) continue
      content.push({ rect: v, path: pathOf(el) })
    }
  }
  const union = content.reduce<Rect | null>(
    (u, c) =>
      u
        ? {
            x: Math.min(u.x, c.rect.x),
            y: Math.min(u.y, c.rect.y),
            r: Math.max(u.r, c.rect.r),
            b: Math.max(u.b, c.rect.b)
          }
        : { ...c.rect },
    null
  )

  // ---- H7: phone column ----
  if (want.has('H7')) {
    const offenders: Offender[] = []
    if (union) {
      const width = union.r - union.x
      const offCentre = (union.x + union.r) / 2 - vw / 2
      if (width > 480 + TOL || Math.abs(offCentre) > 8) {
        const left = content.reduce((a, c) => (c.rect.x < a.rect.x ? c : a))
        const right = content.reduce((a, c) => (c.rect.r > a.rect.r ? c : a))
        const detail = `content is ${Math.round(width)} px wide, its centre ${Math.round(offCentre)} px off the middle`
        offenders.push({ path: left.path, rect: out(left.rect), detail: `leftmost; ${detail}` })
        if (right !== left)
          offenders.push({
            path: right.path,
            rect: out(right.rect),
            detail: `rightmost; ${detail}`
          })
      }
    }
    report('H7', offenders, 'the player view is not a centred column of at most 480 px')
  }

  // ---- H8: safe area ----
  if (want.has('H8')) {
    const bands: Rect[] = []
    if (input.insets.top > 0) bands.push({ x: 0, y: 0, r: vw, b: input.insets.top })
    if (input.insets.bottom > 0) bands.push({ x: 0, y: vh - input.insets.bottom, r: vw, b: vh })
    const offenders: Offender[] = []
    const inBand = (r: Rect) => bands.some((band) => intersect(r, band) !== null)
    for (const el of controls) {
      const b = toRect(el.getBoundingClientRect())
      if (inBand(b))
        offenders.push({
          path: pathOf(el),
          rect: out(b),
          text: snippet(el.textContent),
          detail: 'a control under a system bar'
        })
    }
    for (const t of texts) {
      const v = visibleTextRects(t).find(inBand)
      if (v)
        offenders.push({
          path: `${pathOf(t.parent)} ::text`,
          rect: out(v),
          text: snippet(t.node.data),
          detail: 'text under a system bar'
        })
    }
    report(
      'H8',
      offenders,
      `${offenders.length} control(s) or text box(es) in the safe-area insets`
    )
  }

  // ---- soft measurements ----
  if (want.has('S1')) {
    const offenders: Offender[] = []
    for (const el of controls) {
      const b = toRect(el.getBoundingClientRect())
      if (b.r - b.x < 43.5 || b.b - b.y < 43.5) {
        offenders.push({
          path: pathOf(el),
          rect: out(b),
          text: snippet(el.textContent),
          detail: `${Math.round(b.r - b.x)}×${Math.round(b.b - b.y)} px`
        })
      }
    }
    report('S1', offenders, `${offenders.length} control(s) smaller than 44×44 px`)
  }
  for (const [check, min] of [
    ['S2', 12],
    ['S3', 16]
  ] as const) {
    if (!want.has(check)) continue
    const offenders: Offender[] = []
    for (const t of texts) {
      if (t.font >= min || visibleTextRects(t).length === 0) continue
      offenders.push({
        path: pathOf(t.parent),
        rect: out(t.rects[0]),
        text: snippet(t.node.data),
        detail: `${t.font} px`
      })
    }
    report(check, offenders, `${offenders.length} text(s) smaller than ${min} px`)
  }
  if (want.has('S5')) {
    const boxes = texts.flatMap((t, i) => visibleTextRects(t).map((r) => ({ r, i, t })))
    const offenders: Offender[] = []
    for (let a = 0; a < boxes.length && a < 3000; a++) {
      for (let b = a + 1; b < boxes.length && b < 3000; b++) {
        if (boxes[a].i === boxes[b].i) continue
        const v = intersect(boxes[a].r, boxes[b].r)
        if (!v) continue
        const h = Math.min(boxes[a].r.b - boxes[a].r.y, boxes[b].r.b - boxes[b].r.y)
        if (v.r - v.x <= 2 || v.b - v.y <= Math.max(2, 0.3 * h)) continue
        offenders.push({
          path: `${pathOf(boxes[a].t.parent)} ⨯ ${pathOf(boxes[b].t.parent)}`,
          rect: out(v),
          text: `${snippet(boxes[a].t.node.data)} ⨯ ${snippet(boxes[b].t.node.data)}`
        })
      }
    }
    report('S5', offenders, `${offenders.length} overlapping text box pair(s)`)
  }
  if (want.has('S6') && input.names.length > 0) {
    const offenders: Offender[] = []
    for (const el of elements) {
      const clip = clipOf(el)
      if (!clip || !clip.scroll || el.closest('[data-auto-scroll]')) continue
      const overflowing =
        el.scrollHeight > el.clientHeight + TOL || el.scrollWidth > el.clientWidth + TOL
      if (!overflowing) continue
      const text = el.textContent ?? ''
      const held = input.names.filter((name) => text.includes(name))
      if (held.length === 0) continue
      offenders.push({
        path: pathOf(el),
        rect: out(toRect(el.getBoundingClientRect())),
        detail: `holds ${held.length} player name(s) and doesn't scroll by itself`
      })
    }
    report('S6', offenders, 'a host list of players needs a scroll nobody makes')
  }
  if (want.has('S7')) {
    const share = union ? area(intersect(union, VIEWPORT) ?? union) / (vw * vh) : 0
    report(
      'S7',
      union && share < 0.3
        ? [
            {
              path: '(content)',
              rect: out(union),
              detail: `${Math.round(share * 100)} % of the screen`
            }
          ]
        : [],
      'the content covers less than 30 % of the screen'
    )
  }
  let mainHeadingPx = 0
  for (const t of texts) {
    if (t.font > mainHeadingPx && visibleTextRects(t).length > 0) mainHeadingPx = t.font
  }

  // ---- H9: viewport units, on the CSS object model. Every vh/lvh length in a height, min/max-height,
  // top or bottom declaration is shifted by 7777px for a moment: an element whose computed value moves
  // gets it from vh/lvh (a later declaration that overrides it keeps the element still). A length
  // inside a var() fallback is left alone: calc(var(--vh, 1vh) * 100) is the approved pattern. ----
  if (want.has('H9')) {
    const PROPS = ['height', 'min-height', 'max-height', 'top', 'bottom']
    const subjects = elements.filter(
      (el) => el instanceof HTMLElement || el.tagName.toLowerCase() === 'svg'
    )
    const read = () => subjects.map((el) => PROPS.map((p) => cs(el).getPropertyValue(p)))
    const before = read()
    const boxes = subjects.map((el) => out(toRect(el.getBoundingClientRect())))
    const changed: {
      style: CSSStyleDeclaration
      prop: string
      value: string
      priority: string
      source: string
    }[] = []
    const rewrite = (value: string): string | null => {
      const fallbacks: [number, number][] = []
      for (const m of value.matchAll(/var\(/gi)) {
        let depth = 0
        let i = m.index ?? 0
        for (; i < value.length; i++) {
          if (value[i] === '(') depth++
          else if (value[i] === ')' && --depth === 0) break
        }
        fallbacks.push([m.index ?? 0, i])
      }
      let hit = false
      const next = value.replace(
        /(\d*\.?\d+)(l?vh)\b/gi,
        (all: string, num: string, unit: string, offset: number) => {
          if (fallbacks.some(([a, b]) => offset > a && offset < b)) return all
          hit = true
          return `calc(${num}${unit} + 7777px)`
        }
      )
      return hit ? next : null
    }
    const visit = (style: CSSStyleDeclaration, source: string) => {
      for (const prop of PROPS) {
        const value = style.getPropertyValue(prop)
        if (!value) continue
        const next = rewrite(value)
        if (next === null) continue
        const priority = style.getPropertyPriority(prop)
        style.setProperty(prop, next, priority)
        if (style.getPropertyValue(prop) === value) continue
        changed.push({ style, prop, value, priority, source })
      }
    }
    const walk = (rules: CSSRuleList) => {
      for (const rule of rules) {
        if (rule.type === CSSRule.KEYFRAMES_RULE) continue
        const styled = rule as CSSRule & {
          style?: CSSStyleDeclaration
          selectorText?: string
          cssRules?: CSSRuleList
        }
        if (styled.style && styled.selectorText !== undefined)
          visit(styled.style, styled.selectorText)
        if (styled.cssRules) walk(styled.cssRules)
      }
    }
    const freeze = document.createElement('style')
    freeze.textContent = '*, *::before, *::after { transition: none !important; }'
    document.head.appendChild(freeze)
    const offenders: Offender[] = []
    try {
      for (const sheet of [...document.styleSheets]) {
        if (sheet.ownerNode === freeze) continue
        let rules: CSSRuleList
        try {
          rules = sheet.cssRules
        } catch {
          continue // a cross-origin sheet (Google Fonts): it sets no heights
        }
        walk(rules)
      }
      for (const el of subjects) visit((el as HTMLElement).style, 'style attribute')
      if (changed.length > 0) {
        const after = read()
        subjects.forEach((el, i) => {
          PROPS.forEach((prop, p) => {
            if (after[i][p] === before[i][p]) return
            const source = changed.find(
              (c) =>
                c.prop === prop &&
                (c.style === (el as HTMLElement).style ||
                  (() => {
                    try {
                      return c.source !== 'style attribute' && el.matches(c.source)
                    } catch {
                      return false
                    }
                  })())
            )
            // Moved without a vh declaration of its own: it follows one elsewhere, a percentage
            // (h-full) of a vh-sized ancestor or an auto height around vh-sized content. That one
            // is the offence; this element would only repeat it.
            if (!source) return
            offenders.push({
              path: `${source.source} { ${prop}: ${source.value} }`,
              rect: boxes[i],
              detail: pathOf(el)
            })
          })
        })
      }
    } finally {
      for (const c of changed.reverse()) c.style.setProperty(c.prop, c.value, c.priority)
      freeze.remove()
      void document.body?.offsetHeight
    }
    report('H9', offenders, `${offenders.length} element(s) sized by vh/lvh`)
  }

  return { results, h3, visibleNames: [], mainHeadingPx }
}
