// The device sweep at a checkpoint: the project's context is resized in place through each of its
// devices (docs/ui-requirements.md §1), with the device's safe-area insets in the edge and app modes,
// settled and screenshotted. T3's audit runs at the same point, once per device.
import crypto from 'node:crypto'
import fs from 'node:fs'
import path from 'node:path'
import { debug } from './debug'
import type { Session } from './driver'
import type { ShotRecord } from './records'
import { VISUAL_DIR, slug } from './paths'

export async function sweep(
  session: Session,
  scenario: string,
  label: string,
  key: string
): Promise<ShotRecord[]> {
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
    debug('screenshot taken')
    shots.push({
      group: session.group.id,
      device: device.id,
      width: device.width,
      height: device.height,
      mode: device.mode,
      insets: device.insets,
      file,
      sha1: crypto.createHash('sha1').update(png).digest('hex'),
      pageMs: session.now
    })
  }
  // Back to the base size the replay runs at
  await session.setDevice(session.group.devices[0])
  return shots
}
