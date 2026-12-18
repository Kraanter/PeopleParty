// Every request that would leave the machine is answered here, so a replay is the same on every run:
// the GitHub releases API from a fixed stub, Plausible blocked, Google Fonts from a disk cache (filled
// on the first run, which needs the network), anything else aborted and reported.
import crypto from 'node:crypto'
import fs from 'node:fs'
import path from 'node:path'
import type { BrowserContext, Route } from '@playwright/test'
import { BASE_URL, FONT_CACHE_DIR } from './paths'

// The fake clock's start (page.clock.install): every Date the app sees counts from here
export const EPOCH = Date.UTC(2026, 5, 1, 12, 0, 0)

const DAY = 24 * 60 * 60 * 1000
// Older than HostRoute's 90-day "New version!" sticker, so the landing page shows the usual state
const RELEASE = {
  tag_name: 'v1.4.0',
  published_at: new Date(EPOCH - 200 * DAY).toISOString(),
  body: 'Release notes of the visual suite stub.'
}

async function fromFontCache(route: Route, engine: string, problems: string[]) {
  const url = route.request().url()
  // Google Fonts serves CSS per user agent, so the engine is part of the key
  const key = crypto.createHash('sha1').update(`${engine} ${url}`).digest('hex')
  const body = path.join(FONT_CACHE_DIR, `${key}.bin`)
  const meta = path.join(FONT_CACHE_DIR, `${key}.json`)
  if (fs.existsSync(body) && fs.existsSync(meta)) {
    const { status, contentType } = JSON.parse(fs.readFileSync(meta, 'utf8'))
    await route.fulfill({
      status,
      contentType,
      body: fs.readFileSync(body),
      headers: { 'access-control-allow-origin': '*' }
    })
    return
  }
  try {
    const response = await route.fetch({ timeout: 20_000 })
    const bytes = await response.body()
    if (response.ok()) {
      fs.mkdirSync(FONT_CACHE_DIR, { recursive: true })
      // Written aside and renamed: several workers may fill the same entry at once
      const unique = `${process.pid}-${crypto.randomUUID()}`
      fs.writeFileSync(`${body}.${unique}`, bytes)
      fs.renameSync(`${body}.${unique}`, body)
      const contentType = response.headers()['content-type'] ?? 'application/octet-stream'
      fs.writeFileSync(
        `${meta}.${unique}`,
        JSON.stringify({ status: response.status(), contentType })
      )
      fs.renameSync(`${meta}.${unique}`, meta)
    }
    await route.fulfill({ response, body: bytes })
  } catch {
    problems.push(`font not cached and not reachable: ${url} (run once with the network)`)
    await route.abort()
  }
}

// `problems` collects what the report should show: unexpected external requests, uncached fonts
export async function installStubs(context: BrowserContext, engine: string, problems: string[]) {
  // Routes run newest first, so this catch-all is the fallback for everything not answered below
  await context.route(
    (url) => url.origin !== BASE_URL,
    async (route) => {
      problems.push(`unexpected external request: ${route.request().url()}`)
      await route.abort()
    }
  )
  await context.route(
    'https://api.github.com/repos/Kraanter/PeopleParty/releases/latest',
    (route) => route.fulfill({ json: RELEASE })
  )
  await context.route('https://api.github.com/repos/Kraanter/PeopleParty/releases', (route) =>
    route.fulfill({ json: [RELEASE] })
  )
  await context.route('https://plausible.siemgerritsen.nl/**', (route) =>
    route.fulfill({ contentType: 'text/javascript', body: '' })
  )
  await context.route(/^https:\/\/fonts\.(googleapis|gstatic)\.com\//, (route) =>
    fromFontCache(route, engine, problems)
  )
}

// A seeded Math.random (mulberry32), installed before any page script runs: the app's own randomness
// (animations, confetti) must not change a screenshot between runs
export function seededRandomScript(seed: number): string {
  return `(() => {
    let a = ${seed >>> 0}
    Math.random = () => {
      a = (a + 0x6d2b79f5) | 0
      let t = Math.imul(a ^ (a >>> 15), 1 | a)
      t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296
    }
  })()`
}

// A smooth scroll runs on real time, not the page clock, so where it stands at a screenshot would
// depend on the machine's load (the leaderboard scrolls the player's own row to the middle on mount).
// Like a CSS animation in settle(), it is fast-forwarded: every smooth scroll lands at once.
export function instantScrollScript(): string {
  return `(() => {
    const instant = (o) =>
      o !== null && typeof o === 'object' && o.behavior === 'smooth' ? { ...o, behavior: 'instant' } : o
    const patch = (target, name) => {
      const original = target[name]
      target[name] = function (...args) {
        return original.apply(this, args.map(instant))
      }
    }
    patch(Element.prototype, 'scrollIntoView')
    for (const name of ['scroll', 'scrollTo', 'scrollBy']) {
      patch(Element.prototype, name)
      patch(window, name)
    }
  })()`
}

export function maxTouchPointsScript(points: number): string {
  return `Object.defineProperty(Navigator.prototype, 'maxTouchPoints', { get: () => ${points}, configurable: true })`
}
