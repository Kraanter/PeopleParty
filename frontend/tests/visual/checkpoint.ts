// The device sweep at a checkpoint: the project's context is resized in place through each of its
// devices (docs/ui-requirements.md §1), with the device's safe-area insets in the edge and app modes,
// settled, screenshotted and audited (§5, checks.ts). S4 compares two host devices afterwards.
import crypto from 'node:crypto'
import fs from 'node:fs'
import path from 'node:path'
import { auditAt, type AuditTarget } from './checks'
import { debug } from './debug'
import type { Session } from './driver'
import type { ShotRecord } from './records'
import { VISUAL_DIR, slug } from './paths'

export interface SweepTarget extends AuditTarget {
  scenario: string
  label: string
}

export async function sweep(session: Session, target: SweepTarget): Promise<ShotRecord[]> {
  const { scenario, label, key } = target
  const shots: ShotRecord[] = []
  for (const device of session.group.devices) {
    await session.setDevice(device)
    await session.settle(key)
    const file = path.join(
      'shots',
      scenario,
      label,
      slug(key),
      `${session.group.id}-${device.id}.png`
    )
    const absolute = path.join(VISUAL_DIR, file)
    fs.mkdirSync(path.dirname(absolute), { recursive: true })
    debug('screenshot', device.id)
    const png = await session.page.screenshot({
      path: absolute,
      animations: 'disabled',
      scale: 'css',
      caret: 'hide'
    })
    debug('audit', device.id)
    // After the screenshot: H9 shifts styles for a moment, and H3 may run the clock
    const audit = await auditAt(session.page, device, target, (ms) => session.advance(ms))
    shots.push({
      group: session.group.id,
      device: device.id,
      width: device.width,
      height: device.height,
      mode: device.mode,
      insets: device.insets,
      file,
      sha1: crypto.createHash('sha1').update(png).digest('hex'),
      pageMs: session.now,
      audit
    })
  }
  scaleCheck(shots)
  // Back to the base size the replay runs at
  await session.setDevice(session.group.devices[0])
  return shots
}

// S4: the main heading has the same px size at tv-720 and at tv-4k, so the layout doesn't scale
function scaleCheck(shots: ShotRecord[]) {
  const small = shots.find((s) => s.device === 'tv-720')?.audit
  const big = shots.find((s) => s.device === 'tv-4k')?.audit
  if (!small || !big || !big.applies.includes('S4')) return
  if (small.mainHeadingPx > 0 && small.mainHeadingPx === big.mainHeadingPx) {
    big.warnings.push({
      check: 'S4',
      message: `the main heading is ${small.mainHeadingPx} px at tv-720 and at tv-4k: the layout doesn't scale`,
      offenders: [],
      count: 1
    })
  }
}
