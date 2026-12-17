// After a run: one contact sheet per screen (every device size of every context in one labelled PNG,
// rendered by Playwright itself), the gallery for the owner, report.md and the shots.sha1 manifest
import fs from 'node:fs'
import path from 'node:path'
import { chromium } from '@playwright/test'
import { readRecords, type ReplayRecord, type ShotRecord } from './records'
import { SHEETS_DIR, VISUAL_DIR, slug } from './paths'

// Thumbnail heights: a host screen is wide, a phone screen tall
const HOST_HEIGHT = 300
const PLAYER_HEIGHT = 440

interface Sheet {
  scenario: string
  game: string
  fixture: string
  label: string
  name: string
  role: string
  key: string
  order: number // the checkpoint's position in its replay
  shots: ShotRecord[]
  file: string // relative to test-results/visual
}

const escape = (text: string) =>
  text.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]!)

function collectSheets(records: ReplayRecord[]): Sheet[] {
  const sheets = new Map<string, Sheet>()
  for (const record of records) {
    record.checkpoints.forEach((checkpoint, order) => {
      const id = `${record.scenario}|${record.label}|${checkpoint.key}`
      let sheet = sheets.get(id)
      if (!sheet) {
        sheet = {
          scenario: record.scenario,
          game: record.game,
          fixture: record.fixture,
          label: record.label,
          name: record.name,
          role: record.role,
          key: checkpoint.key,
          order,
          shots: [],
          file: path.join('sheets', record.scenario, record.label, `${slug(checkpoint.key)}.png`)
        }
        sheets.set(id, sheet)
      }
      sheet.order = Math.max(sheet.order, order)
      sheet.shots.push(...checkpoint.shots)
    })
  }
  return [...sheets.values()]
}

function sheetHtml(sheet: Sheet): string {
  const height = sheet.role === 'host' ? HOST_HEIGHT : PLAYER_HEIGHT
  const figures = sheet.shots.map((shot) => {
    const scale = height / shot.height
    const width = Math.round(shot.width * scale)
    // The bands the system bars cover in the edge and app modes: what sits there is hidden on a phone
    const bands =
      (shot.insets.top
        ? `<div class="band" style="top:0;height:${shot.insets.top * scale}px"></div>`
        : '') +
      (shot.insets.bottom
        ? `<div class="band" style="bottom:0;height:${shot.insets.bottom * scale}px"></div>`
        : '')
    const src = path.join(VISUAL_DIR, shot.file)
    return `<figure><div class="frame" style="width:${width}px;height:${height}px">
      <img src="file://${encodeURI(src)}" width="${width}" height="${height}">${bands}</div>
      <figcaption><b>${escape(shot.device)}</b> ${shot.width}×${shot.height}
      <span>${escape(shot.group)}${shot.mode !== 'tab' ? ' · ' + shot.mode : ''}</span></figcaption></figure>`
  })
  return `<!doctype html><html><head><meta charset="utf-8"><style>
    body { margin: 0; padding: 16px; font: 13px system-ui, sans-serif; background: #f2f2f2; width: max-content; max-width: 3000px; }
    h1 { font-size: 16px; margin: 0 0 12px; }
    .grid { display: flex; flex-wrap: wrap; gap: 14px; align-items: flex-end; }
    figure { margin: 0; }
    .frame { position: relative; outline: 1px solid #888; background: white; }
    .frame img { display: block; }
    .band { position: absolute; left: 0; right: 0; background: repeating-linear-gradient(45deg, rgba(220,0,0,.35) 0 6px, rgba(220,0,0,.15) 6px 12px); }
    figcaption { margin-top: 4px; } figcaption span { color: #666; }
  </style></head><body>
  <h1>${escape(sheet.scenario)} · ${escape(sheet.name)} (${escape(sheet.label)}) · ${escape(sheet.key)}</h1>
  <div class="grid">${figures.join('')}</div></body></html>`
}

async function renderSheets(sheets: Sheet[]) {
  if (sheets.length === 0) return
  const browser = await chromium.launch()
  try {
    const page = await browser.newPage({ viewport: { width: 1200, height: 800 } })
    const scratch = path.join(SHEETS_DIR, '.sheet.html')
    fs.mkdirSync(SHEETS_DIR, { recursive: true })
    for (const sheet of sheets) {
      fs.writeFileSync(scratch, sheetHtml(sheet))
      await page.goto(`file://${encodeURI(scratch)}`)
      await page.evaluate(() =>
        Promise.all([...document.images].map((image) => image.decode().catch(() => undefined)))
      )
      const absolute = path.join(VISUAL_DIR, sheet.file)
      fs.mkdirSync(path.dirname(absolute), { recursive: true })
      await page.screenshot({ path: absolute, fullPage: true })
    }
    fs.rmSync(scratch, { force: true })
  } finally {
    await browser.close()
  }
}

function galleryHtml(records: ReplayRecord[], sheets: Sheet[]): string {
  const byScenario = new Map<string, Sheet[]>()
  for (const sheet of sheets) {
    byScenario.set(sheet.scenario, [...(byScenario.get(sheet.scenario) ?? []), sheet])
  }
  const sections = [...byScenario.keys()].sort().map((scenario) => {
    const scenarioSheets = byScenario.get(scenario)!
    const labels = [...new Set(scenarioSheets.map((s) => s.label))]
    const rows = labels.map((label) => {
      const own = scenarioSheets.filter((s) => s.label === label).sort((a, b) => a.order - b.order)
      const failed = records.filter(
        (r) =>
          r.scenario === scenario && r.label === label && (r.errors.length || r.problems.length)
      )
      const problems = failed
        .map(
          (r) =>
            `<li><b>${escape(r.group)}</b>: ${escape([...r.problems, ...r.errors].slice(0, 5).join(' | '))}</li>`
        )
        .join('')
      return `<h3>${escape(own[0].name)} <small>${escape(label)}</small></h3>
        ${problems ? `<ul class="problems">${problems}</ul>` : ''}
        <div class="row">${own
          .map(
            (s) =>
              `<a href="${encodeURI(s.file)}"><img loading="lazy" src="${encodeURI(s.file)}"><span>${escape(s.key)}</span></a>`
          )
          .join('')}</div>`
    })
    return `<h2 id="${escape(scenario)}">${escape(scenario)}</h2>${rows.join('')}`
  })
  const index = [...byScenario.keys()]
    .sort()
    .map((s) => `<a href="#${escape(s)}">${escape(s)}</a>`)
    .join(' · ')
  return `<!doctype html><html><head><meta charset="utf-8"><title>People Party visual suite</title><style>
    body { font: 14px system-ui, sans-serif; margin: 24px; }
    .row { display: flex; flex-wrap: wrap; gap: 12px; }
    .row a { display: flex; flex-direction: column; width: 320px; color: inherit; text-decoration: none; }
    .row img { width: 320px; border: 1px solid #ccc; } .row span { font-size: 12px; color: #444; }
    .problems { color: #a00; } small { color: #666; font-weight: normal; }
  </style></head><body><h1>People Party visual suite</h1><p>${index}</p>${sections.join('')}</body></html>`
}

function reportMarkdown(records: ReplayRecord[], sheets: Sheet[]): string {
  const replays = records.filter((r) => r.kind === 'replay')
  const pages = records.filter((r) => r.kind === 'page')
  const shots = records.reduce(
    (n, r) => n + r.checkpoints.reduce((m, c) => m + c.shots.length, 0),
    0
  )
  const failed = records.filter((r) => r.status === 'failed')
  const withErrors = records.filter((r) => r.errors.length > 0)
  const lines = [
    '# Visual suite report',
    '',
    `- Replays: ${replays.length} (${replays.filter((r) => r.status === 'failed').length} failed), static pages: ${pages.length}`,
    `- Screenshots: ${shots}, contact sheets: ${sheets.length} (\`sheets/\`, browse \`gallery.html\`)`,
    `- Harness failures: ${failed.length}; replays and pages with page errors: ${withErrors.length}`,
    `- Total replay time: ${Math.round(records.reduce((n, r) => n + r.durationMs, 0) / 1000)} s (summed over workers)`,
    '',
    '## Replays',
    '',
    '| Scenario | Recipient | Project | Status | Checkpoints | Page errors | Time |',
    '|---|---|---|---|---|---|---|',
    ...records.map(
      (r) =>
        `| ${r.scenario} | ${r.name.replace(/\|/g, '\\|')} (${r.label}) | ${r.group} | ${r.status} | ${r.checkpoints.length} | ${r.errors.length} | ${Math.round(r.durationMs / 1000)} s |`
    )
  ]
  if (failed.length > 0) {
    lines.push('', '## Harness failures', '')
    for (const r of failed) {
      lines.push(`- **${r.scenario} ${r.label} [${r.group}]**: ${r.problems.join('; ')}`)
    }
  }
  // Page errors grouped by message, with where they happened
  const errors = new Map<string, Set<string>>()
  for (const r of records) {
    for (const error of r.errors) {
      const where = errors.get(error) ?? new Set<string>()
      where.add(`${r.scenario} ${r.label} [${r.group}]`)
      errors.set(error, where)
    }
  }
  if (errors.size > 0) {
    lines.push('', '## Page errors (H5 from T3 on)', '')
    for (const [error, where] of errors) {
      lines.push(
        `- \`${error.slice(0, 300).replace(/`/g, "'")}\` (${where.size}×): ${[...where].slice(0, 6).join(', ')}`
      )
    }
  }
  const notes = new Map<string, number>()
  for (const r of records) {
    for (const note of r.notes) {
      const line = `${r.scenario} ${r.label} (${r.group}): ${note}`
      notes.set(line, (notes.get(line) ?? 0) + 1)
    }
  }
  if (notes.size > 0) {
    lines.push('', '## Notes', '')
    for (const [note, count] of notes) lines.push(`- ${note}${count > 1 ? ` (${count}×)` : ''}`)
  }
  const skipped = records.flatMap((r) =>
    r.skipped.map((s) => `${r.scenario} ${r.label}: \`${s.key}\`, ${s.reason}`)
  )
  if (skipped.length > 0) {
    lines.push(
      '',
      '## Screens without a checkpoint',
      '',
      ...[...new Set(skipped)].map((s) => `- ${s}`)
    )
  }
  return lines.join('\n') + '\n'
}

export async function buildReport(): Promise<{ failed: number; errors: number }> {
  const records = readRecords()
  const sheets = collectSheets(records)
  await renderSheets(sheets)
  fs.mkdirSync(VISUAL_DIR, { recursive: true })
  fs.writeFileSync(path.join(VISUAL_DIR, 'gallery.html'), galleryHtml(records, sheets))
  fs.writeFileSync(path.join(VISUAL_DIR, 'report.md'), reportMarkdown(records, sheets))
  const manifest = records
    .flatMap((r) => r.checkpoints.flatMap((c) => c.shots.map((s) => `${s.sha1}  ${s.file}`)))
    .sort((a, b) => a.slice(42).localeCompare(b.slice(42)))
  fs.writeFileSync(path.join(VISUAL_DIR, 'shots.sha1'), manifest.join('\n') + '\n')
  return {
    failed: records.filter((r) => r.status === 'failed').length,
    errors: records.filter((r) => r.errors.length > 0).length
  }
}
