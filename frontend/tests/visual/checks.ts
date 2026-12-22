// Which docs/ui-requirements.md §5 checks apply where, and how they're run: the in-page audit
// (audit.ts) at every checkpoint and device, H3's auto-scroll sampling on the page clock, and the
// helpers of the driver-level checks (H5 page errors, H10 Enter joins). S4 compares two devices and
// is done after a host sweep (checkpoint.ts).
import type { Locator, Page } from '@playwright/test'
import { auditPage, backgroundImageSizes, type AuditInput, type H3Scan } from './audit'
import type { Device, Role } from './devices'
import { isHard, type AuditRecord, type CheckId, type CheckResult } from './records'

// The checks the in-page audit answers (H3 partly: checks.ts finishes it)
const IN_PAGE = new Set<CheckId>([
  'H1',
  'H2',
  'H3',
  'H4',
  'H6',
  'H7',
  'H8',
  'H9',
  'S1',
  'S2',
  'S3',
  'S5',
  'S6',
  'S7'
])
const MAX_OFFENDERS = 8
// H3(b): how often an auto-scrolling list is sampled while the screen stays up
const SAMPLE_STEP = 250

export interface AuditTarget {
  key: string // the screen key (docs/ui-requirements.md §3) or <role>/page/<label>
  role: Role
  names: string[] // every player in the party (H3, S6); empty on a page without a fixture
  h3: boolean // a §3 screen that must account for every player (screens.ts)
  remaining: number // fixture ms the screen stays up after the checkpoint (H3's auto-scroll)
}

// docs/ui-requirements.md §5, "Applies to", by the device's context. Landscape phones only check the
// rotate overlay: the layout under it isn't checked (§4). H4 also covers the tablet and the desktop
// joiner: §5's "portrait" is set against the landscape overlay case, and their controls must be
// reachable too.
export function applicableChecks(device: Device, target: AuditTarget): CheckId[] {
  const h3: CheckId[] = target.h3 ? ['H3'] : []
  switch (device.context) {
    case 'host':
      return [
        'H1',
        'H2',
        ...h3,
        'H5',
        ...(device.id === 'tv-1080' ? (['S3'] as const) : []),
        ...(device.id === 'tv-4k' ? (['S4', 'S7'] as const) : []),
        'S5',
        ...(target.key.startsWith('host/leaderboard/') ? [] : (['S6'] as const))
      ]
    case 'landscape':
      return ['H5', 'H6']
    case 'phone':
      return [
        'H1',
        'H2',
        ...h3,
        'H4',
        'H5',
        ...(device.mode === 'tab' ? [] : (['H8'] as const)),
        'H9',
        'S1',
        'S2',
        'S5'
      ]
    case 'tablet':
    case 'desktop':
      return ['H1', 'H2', ...h3, 'H4', 'H5', 'H7', 'H9', 'S5']
  }
}

// The audit of the page as it stands at one device. `advance` runs the page clock (H3's sampling of
// an auto-scrolling list through the screen's remaining time).
export async function auditAt(
  page: Page,
  device: Device,
  target: AuditTarget,
  advance: (ms: number) => Promise<void>
): Promise<AuditRecord> {
  const started = Date.now()
  const applies = applicableChecks(device, target)
  const input: AuditInput = {
    mode: 'audit',
    checks: applies.filter((c) => IN_PAGE.has(c)),
    insets: device.insets,
    names: target.names,
    maxOffenders: MAX_OFFENDERS,
    imageSizes: applies.some((c) => c === 'H7' || c === 'S7') ? await imageSizes(page) : {}
  }
  const output = await page.evaluate(auditPage, input)
  const results: CheckResult[] = output.results
    .filter((r) => !r.ok)
    .map(({ check, message, offenders, count }) => ({ check, message, offenders, count }))
  if (output.h3) {
    const h3 = await finishH3(page, device, output.h3, target, advance)
    if (h3) results.push(h3)
  }
  return {
    applies,
    failures: results.filter((r) => isHard(r.check)),
    warnings: results.filter((r) => !isHard(r.check)),
    mainHeadingPx: output.mainHeadingPx,
    ms: Date.now() - started
  }
}

// The natural sizes of the page's background images, for H7/S7. The images are loaded already (the
// page is settled), so this is quick; bounded by a real timer anyway, since the page's own timers run
// on the paused clock. On a timeout the background images add no content box.
async function imageSizes(page: Page): Promise<Record<string, [number, number]>> {
  let timer: NodeJS.Timeout | undefined
  const timeout = new Promise<Record<string, [number, number]>>((resolve) => {
    timer = setTimeout(() => resolve({}), 5000)
  })
  try {
    return await Promise.race([page.evaluate(backgroundImageSizes), timeout])
  } finally {
    clearTimeout(timer)
  }
}

// H3: names not shown whole, not reachable by scrolling the box that hides them, and on no canvas
// hook must be counted by "+M more" elements, or come on screen in their auto-scroll list (or be
// listed by an animated canvas's data-rendered-names) before the screen changes (sampled on the page
// clock through the screen's remaining time). data-hidden-count is counted once, at the scan
async function finishH3(
  page: Page,
  device: Device,
  scan: H3Scan,
  target: AuditTarget,
  advance: (ms: number) => Promise<void>
): Promise<CheckResult | null> {
  const missing = new Set(scan.unresolved)
  let pending = scan.autoScroll.filter((name) => missing.has(name))
  for (let t = 0; pending.length > 0 && t < target.remaining; t += SAMPLE_STEP) {
    await advance(Math.min(SAMPLE_STEP, target.remaining - t))
    const input: AuditInput = {
      mode: 'names',
      checks: [],
      insets: device.insets,
      names: pending,
      maxOffenders: 0,
      imageSizes: {}
    }
    for (const name of (await page.evaluate(auditPage, input)).visibleNames) missing.delete(name)
    pending = pending.filter((name) => missing.has(name))
  }
  if (missing.size <= scan.counted) return null
  const counted = scan.counted > 0 ? `, ${scan.counted} counted by "+M more"` : ''
  const hook = scan.canvasNoHook
    ? '; names drawn on a canvas need data-rendered-names (no hook)'
    : ''
  return {
    check: 'H3',
    message: `${missing.size} of ${target.names.length} players not accounted for${counted}${hook}`,
    offenders: scan.where.filter((o) => missing.has(o.text ?? '')).slice(0, MAX_OFFENDERS),
    count: missing.size
  }
}

// H5: every uncaught exception and console.error, from load to the end
export function collectErrors(page: Page, sink: (message: string) => void) {
  page.on('pageerror', (error) => sink(`pageerror: ${error.message}`))
  page.on('console', (message) => {
    if (message.type() === 'error') sink(`console.error: ${message.text()}`)
  })
}

// H10: pressing Enter in the name field joins, for when the on-screen keyboard covers the button.
// `joined` tells whether the page has opened its join socket since; `wait` lets the page act on the key.
export async function enterJoins(
  field: Locator,
  joined: () => boolean,
  wait: () => Promise<void>
): Promise<{ ok: boolean; detail: string }> {
  if (joined()) return { ok: false, detail: 'the page joined before Enter was pressed' }
  await field.press('Enter')
  await wait()
  return joined()
    ? { ok: true, detail: 'Enter in the name field opened the join socket' }
    : { ok: false, detail: 'Enter in the name field did not join' }
}
