// After a run: one contact sheet per screen (every device size of every context in one labelled PNG,
// rendered by Playwright itself, with each device's failing checks and their offenders marked), the
// gallery for the owner, report.md and the shots.sha1 manifest
import fs from 'node:fs'
import path from 'node:path'
import { chromium } from '@playwright/test'
import { tupleId, UNTRIAGED, type Evaluation, type Failure, type Outcome } from './ledger'
import { isHard, readRecords, type ReplayRecord, type ShotRecord } from './records'
import { SHEETS_DIR, VISUAL_DIR, slug } from './paths'
import { H3_SCREENS } from './screens'

// Thumbnail heights: a host screen is wide, a phone screen tall
const HOST_HEIGHT = 300
const PLAYER_HEIGHT = 440
// Lines per report section before "+N more"
const LIST_LIMIT = 200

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
const md = (text: string) => text.replace(/\|/g, '\\|').replace(/`/g, "'")

const sheetFile = (scenario: string, label: string, key: string) =>
  path.join('sheets', scenario, label, `${slug(key)}.png`)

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
          file: sheetFile(record.scenario, record.label, checkpoint.key)
        }
        sheets.set(id, sheet)
      }
      sheet.order = Math.max(sheet.order, order)
      sheet.shots.push(...checkpoint.shots)
    })
  }
  return [...sheets.values()]
}

const COLORS: Record<Outcome | 'warn', string> = {
  NEW: '#d00',
  known: '#e08000',
  FIXED: '#090',
  STALE: '#808',
  warn: '#888'
}

// A shot's marks: its hard failures (NEW or known), warnings, and ledger entries that now pass
function marks(sheet: Sheet, shot: ShotRecord, evaluation: Evaluation) {
  const tuple = (check: string) =>
    tupleId({
      fixture: sheet.scenario,
      recipient: sheet.label,
      screen: sheet.key,
      device: shot.device,
      check: check as Failure['check']
    })
  const hard = (shot.audit?.failures ?? []).map((f) => ({
    result: f,
    outcome: evaluation.outcomes.get(tuple(f.check)) ?? 'NEW'
  }))
  const fixed = (shot.audit?.applies ?? [])
    .filter((c) => isHard(c) && evaluation.outcomes.get(tuple(c)) === 'FIXED')
    .map((c) => c)
  return { hard, warnings: shot.audit?.warnings ?? [], fixed }
}

function sheetHtml(sheet: Sheet, evaluation: Evaluation): string {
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
    const { hard, warnings, fixed } = marks(sheet, shot, evaluation)
    // The offenders of each hard failure, outlined in its outcome's colour
    const boxes = hard
      .flatMap(({ result, outcome }) =>
        result.offenders
          .filter((o) => o.rect)
          .map(
            (o) =>
              `<div class="box" style="left:${o.rect![0] * scale}px;top:${o.rect![1] * scale}px;width:${Math.max(2, o.rect![2] * scale)}px;height:${Math.max(2, o.rect![3] * scale)}px;border-color:${COLORS[outcome]}"></div>`
          )
      )
      .join('')
    const badges = [
      ...hard.map(
        ({ result, outcome }) =>
          `<span class="badge" style="background:${COLORS[outcome]}" title="${escape(result.message)}">${result.check}${outcome === 'NEW' ? ' NEW' : ''}</span>`
      ),
      ...fixed.map(
        (c) => `<span class="badge" style="background:${COLORS.FIXED}">${c} fixed</span>`
      ),
      ...warnings.map(
        (w) =>
          `<span class="badge" style="background:${COLORS.warn}" title="${escape(w.message)}">${w.check}</span>`
      )
    ].join('')
    const src = path.join(VISUAL_DIR, shot.file)
    return `<figure><div class="frame" style="width:${width}px;height:${height}px">
      <img src="file://${encodeURI(src)}" width="${width}" height="${height}">${bands}${boxes}</div>
      <figcaption><b>${escape(shot.device)}</b> ${shot.width}×${shot.height}
      <span>${escape(shot.group)}${shot.mode !== 'tab' ? ' · ' + shot.mode : ''}</span>
      <div class="badges" style="max-width:${Math.max(width, 120)}px">${badges}</div></figcaption></figure>`
  })
  return `<!doctype html><html><head><meta charset="utf-8"><style>
    body { margin: 0; padding: 16px; font: 13px system-ui, sans-serif; background: #f2f2f2; width: max-content; max-width: 3000px; }
    h1 { font-size: 16px; margin: 0 0 12px; }
    .grid { display: flex; flex-wrap: wrap; gap: 14px; align-items: flex-start; }
    figure { margin: 0; }
    .frame { position: relative; outline: 1px solid #888; background: white; overflow: hidden; }
    .frame img { display: block; }
    .band { position: absolute; left: 0; right: 0; background: repeating-linear-gradient(45deg, rgba(220,0,0,.35) 0 6px, rgba(220,0,0,.15) 6px 12px); }
    .box { position: absolute; border: 2px solid; box-sizing: border-box; }
    figcaption { margin-top: 4px; } figcaption span { color: #666; }
    .badges { display: flex; flex-wrap: wrap; gap: 3px; margin-top: 3px; }
    .badge { color: white; border-radius: 3px; padding: 0 4px; font-size: 11px; font-weight: 600; }
  </style></head><body>
  <h1>${escape(sheet.scenario)} · ${escape(sheet.name)} (${escape(sheet.label)}) · ${escape(sheet.key)}</h1>
  <div class="grid">${figures.join('')}</div></body></html>`
}

async function renderSheets(sheets: Sheet[], evaluation: Evaluation) {
  if (sheets.length === 0) return
  const browser = await chromium.launch()
  try {
    const page = await browser.newPage({ viewport: { width: 1200, height: 800 } })
    const scratch = path.join(SHEETS_DIR, '.sheet.html')
    fs.mkdirSync(SHEETS_DIR, { recursive: true })
    for (const sheet of sheets) {
      fs.writeFileSync(scratch, sheetHtml(sheet, evaluation))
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

// Per sheet: how many of its shots' checks are NEW, known, FIXED, and warnings
function sheetCounts(sheet: Sheet, evaluation: Evaluation) {
  const counts = { NEW: 0, known: 0, FIXED: 0, warn: 0 }
  for (const shot of sheet.shots) {
    const { hard, warnings, fixed } = marks(sheet, shot, evaluation)
    for (const h of hard) counts[h.outcome === 'NEW' ? 'NEW' : 'known']++
    counts.FIXED += fixed.length
    counts.warn += warnings.length
  }
  return counts
}

function galleryHtml(records: ReplayRecord[], sheets: Sheet[], evaluation: Evaluation): string {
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
            `<li><b>${escape(r.group)}</b>: ${escape([...r.problems, ...r.errors.map((e) => `${e.message} (${e.key} @ ${e.device})`)].slice(0, 5).join(' | '))}</li>`
        )
        .join('')
      return `<h3>${escape(own[0].name)} <small>${escape(label)}</small></h3>
        ${problems ? `<ul class="problems">${problems}</ul>` : ''}
        <div class="row">${own
          .map((s) => {
            const c = sheetCounts(s, evaluation)
            const badges = [
              c.NEW ? `<i style="background:${COLORS.NEW}">${c.NEW} NEW</i>` : '',
              c.FIXED ? `<i style="background:${COLORS.FIXED}">${c.FIXED} fixed</i>` : '',
              c.known ? `<i style="background:${COLORS.known}">${c.known} known</i>` : '',
              c.warn ? `<i style="background:${COLORS.warn}">${c.warn} warn</i>` : ''
            ].join('')
            return `<a href="${encodeURI(s.file)}"><img loading="lazy" src="${encodeURI(s.file)}"><span>${escape(s.key)}</span><b>${badges}</b></a>`
          })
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
    .row i { font-style: normal; color: white; border-radius: 3px; padding: 0 4px; margin-right: 3px; font-size: 11px; }
    .problems { color: #a00; } small { color: #666; font-weight: normal; }
  </style></head><body><h1>People Party visual suite</h1><p>${index}</p>${sections.join('')}</body></html>`
}

const gameOf = (f: { fixture: string; game: string }) => f.game || f.fixture

function capped(lines: string[]): string[] {
  return lines.length > LIST_LIMIT
    ? [...lines.slice(0, LIST_LIMIT), `- … and ${lines.length - LIST_LIMIT} more`]
    : lines
}

function failureLine(f: Failure): string {
  const offenders = f.result.offenders
    .slice(0, 3)
    .map(
      (o) =>
        `\`${md(o.path)}\`${o.detail ? ` (${md(o.detail)})` : ''}${o.text ? ` "${md(o.text)}"` : ''}`
    )
    .join('; ')
  const sheet = sheetFile(f.fixture, f.recipient, f.screen)
  return `- **${f.check}** ${f.fixture} ${f.recipient} \`${f.screen}\` @ ${f.device}: ${md(f.result.message)}${offenders ? ` — ${offenders}` : ''} ([sheet](${encodeURI(sheet)}))`
}

function reportMarkdown(records: ReplayRecord[], sheets: Sheet[], evaluation: Evaluation): string {
  const replays = records.filter((r) => r.kind === 'replay')
  const pages = records.filter((r) => r.kind === 'page')
  const shots = records.flatMap((r) => r.checkpoints.flatMap((c) => c.shots))
  const failed = records.filter((r) => r.status === 'failed')
  const { failures, fixed, stale } = evaluation
  const fresh = failures.filter((f) => f.outcome === 'NEW')
  const known = failures.filter((f) => f.outcome === 'known')
  const warnings = shots.reduce((n, s) => n + (s.audit?.warnings.length ?? 0), 0)
  const untriaged = evaluation.entries.filter((e) => e.note === UNTRIAGED).length
  const auditMs = shots.reduce((n, s) => n + (s.audit?.ms ?? 0), 0)
  const red =
    failed.length > 0 ||
    evaluation.invalid.length > 0 ||
    fresh.length > 0 ||
    fixed.length > 0 ||
    stale.length > 0
  const lines = [
    '# Visual suite report',
    '',
    `**${red ? 'RED' : 'GREEN'}**: ${fresh.length} NEW, ${fixed.length} FIXED, ${evaluation.full ? `${stale.length} STALE` : 'STALE not judged (a filtered run)'}, ${failed.length} harness failure(s)${evaluation.invalid.length ? `, ${evaluation.invalid.length} ledger problem(s)` : ''}`,
    '',
    `- Replays: ${replays.length} (${replays.filter((r) => r.status === 'failed').length} failed), static pages: ${pages.length}`,
    `- Screenshots: ${shots.length}, contact sheets: ${sheets.length} (\`sheets/\`, browse \`gallery.html\`)`,
    `- Hard checks: ${known.length} known, ${fresh.length} NEW, ${fixed.length} FIXED, ${stale.length} STALE; warnings: ${warnings}`,
    `- Ledger: ${evaluation.entries.length} entries, ${untriaged} untriaged (\`tests/visual/known-issues.json\`)`,
    `- Total replay time: ${Math.round(records.reduce((n, r) => n + r.durationMs, 0) / 1000)} s, of which audits ${Math.round(auditMs / 1000)} s (summed over workers)`
  ]
  if (evaluation.invalid.length > 0) {
    lines.push('', '## Ledger problems', '', ...evaluation.invalid.map((p) => `- ${p}`))
  }
  if (fresh.length > 0) {
    lines.push('', '## NEW failures', '', ...capped(fresh.map(failureLine)))
  }
  if (fixed.length > 0) {
    lines.push(
      '',
      '## FIXED (remove from the ledger: --prune-ledger)',
      '',
      ...capped(
        fixed.map(
          (t) =>
            `- **${t.check}** ${t.fixture} ${t.recipient} \`${t.screen}\` @ ${t.device} (${md(t.note)})`
        )
      )
    )
  }
  if (stale.length > 0) {
    lines.push(
      '',
      '## STALE (never audited: a renamed screen, or a check that no longer applies there)',
      '',
      ...capped(
        stale.map(
          (t) =>
            `- **${t.check}** ${t.fixture} ${t.recipient} \`${t.screen}\` @ ${t.device} (${md(t.note)})`
        )
      )
    )
  }

  // Known failures whose entry still waits for its triage note (after --record-ledger)
  const untriagedFailures = known.filter((f) => f.note === UNTRIAGED)
  if (untriagedFailures.length > 0) {
    lines.push(
      '',
      '## Untriaged ledger entries (give each a note: the verify-ui skill)',
      '',
      ...capped(untriagedFailures.map(failureLine))
    )
  }

  // Failures by cause: the check and an offender's path, across every fixture
  const causes = new Map<
    string,
    { check: string; path: string; tuples: number; games: Set<string>; fresh: number }
  >()
  for (const f of failures) {
    const paths = new Set(f.result.offenders.map((o) => o.path))
    if (paths.size === 0) paths.add('(no offender)')
    for (const p of paths) {
      const id = `${f.check}|${p}`
      const cause = causes.get(id) ?? {
        check: f.check,
        path: p,
        tuples: 0,
        games: new Set(),
        fresh: 0
      }
      cause.tuples++
      cause.games.add(gameOf(f))
      if (f.outcome === 'NEW') cause.fresh++
      causes.set(id, cause)
    }
  }
  if (causes.size > 0) {
    lines.push(
      '',
      '## Failures by cause',
      '',
      'The check and an offender (a CSS path, the H9 rule, the H5 message), with how many screen × device results it appears in.',
      '',
      '| Check | Offender | Results | NEW | Games |',
      '|---|---|---|---|---|',
      ...[...causes.values()]
        .sort((a, b) => b.tuples - a.tuples)
        .slice(0, 80)
        .map(
          (c) =>
            `| ${c.check} | \`${md(c.path)}\` | ${c.tuples} | ${c.fresh} | ${[...c.games].sort().join(', ')} |`
        )
    )
  }

  // The known backlog, by game and check, with the triage notes
  if (known.length > 0) {
    lines.push('', '## Known issues by game', '')
    const byGame = new Map<string, Failure[]>()
    for (const f of known) byGame.set(gameOf(f), [...(byGame.get(gameOf(f)) ?? []), f])
    for (const game of [...byGame.keys()].sort()) {
      const own = byGame.get(game)!
      lines.push(`### ${game} (${own.length})`, '')
      const byCheck = new Map<string, Failure[]>()
      for (const f of own) byCheck.set(f.check, [...(byCheck.get(f.check) ?? []), f])
      for (const check of [...byCheck.keys()].sort((a, b) =>
        a.localeCompare(b, 'en', { numeric: true })
      )) {
        const notes = new Map<string, number>()
        for (const f of byCheck.get(check)!)
          notes.set(f.note ?? '', (notes.get(f.note ?? '') ?? 0) + 1)
        lines.push(
          `- **${check}** (${byCheck.get(check)!.length}): ${[...notes].map(([n, count]) => `${md(n)} (${count})`).join('; ')}`
        )
      }
      lines.push('')
    }
  }

  // Warnings, by game and check
  const warns = new Map<string, Map<string, { shots: number; paths: Set<string> }>>()
  for (const r of records) {
    for (const c of r.checkpoints) {
      for (const s of c.shots) {
        for (const w of s.audit?.warnings ?? []) {
          const game = r.game || r.scenario
          const byCheck = warns.get(game) ?? new Map()
          const entry = byCheck.get(w.check) ?? { shots: 0, paths: new Set<string>() }
          entry.shots++
          for (const o of w.offenders.slice(0, 2))
            entry.paths.add(o.detail && w.check === 'S4' ? o.detail : o.path)
          if (w.check === 'S4') entry.paths.add(w.message)
          byCheck.set(w.check, entry)
          warns.set(game, byCheck)
        }
      }
    }
  }
  if (warns.size > 0) {
    lines.push('## Warnings by game (soft checks, for the reviewer)', '')
    for (const game of [...warns.keys()].sort()) {
      const byCheck = warns.get(game)!
      lines.push(
        `- **${game}**: ${[...byCheck]
          .sort(([a], [b]) => a.localeCompare(b))
          .map(
            ([check, e]) =>
              `${check} ×${e.shots} (${[...e.paths]
                .slice(0, 3)
                .map((p) => `\`${md(p)}\``)
                .join(', ')})`
          )
          .join('; ')}`
      )
    }
  }

  // §3 rows no screen of this run matched (only for the games the run played)
  const played = new Set(replays.map((r) => r.game))
  const keys = new Map<string, Set<string>>()
  for (const r of replays) {
    for (const c of r.checkpoints) keys.set(r.game, (keys.get(r.game) ?? new Set()).add(c.key))
  }
  const unmatched = H3_SCREENS.filter((row) => {
    const games = row.game === '*' ? [...played] : played.has(row.game) ? [row.game] : []
    return (
      games.length > 0 &&
      !games.some((g) => [...(keys.get(g) ?? [])].some((k) => row.pattern.test(k)))
    )
  })
  if (unmatched.length > 0) {
    lines.push(
      '',
      '## §3 screens H3 never matched (fix the pattern in tests/visual/screens.ts)',
      '',
      ...unmatched.map((row) => `- ${row.game}: ${row.what} \`${row.pattern.source}\``)
    )
  }

  lines.push(
    '',
    '## Replays',
    '',
    '| Scenario | Recipient | Project | Status | Checkpoints | NEW | Known | Page errors | Time |',
    '|---|---|---|---|---|---|---|---|---|',
    ...records.map((r) => {
      const own = failures.filter(
        (f) => f.fixture === r.scenario && f.recipient === r.label && f.group === r.group
      )
      return `| ${r.scenario} | ${md(r.name)} (${r.label}) | ${r.group} | ${r.status} | ${r.checkpoints.length} | ${own.filter((f) => f.outcome === 'NEW').length} | ${own.filter((f) => f.outcome === 'known').length} | ${r.errors.length} | ${Math.round(r.durationMs / 1000)} s |`
    })
  )
  if (failed.length > 0) {
    lines.push('', '## Harness failures', '')
    for (const r of failed) {
      lines.push(`- **${r.scenario} ${r.label} [${r.group}]**: ${r.problems.join('; ')}`)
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

export async function buildReport(evaluation: Evaluation, records: ReplayRecord[] = readRecords()) {
  const sheets = collectSheets(records)
  await renderSheets(sheets, evaluation)
  fs.mkdirSync(VISUAL_DIR, { recursive: true })
  fs.writeFileSync(path.join(VISUAL_DIR, 'gallery.html'), galleryHtml(records, sheets, evaluation))
  fs.writeFileSync(path.join(VISUAL_DIR, 'report.md'), reportMarkdown(records, sheets, evaluation))
  const manifest = records
    .flatMap((r) => r.checkpoints.flatMap((c) => c.shots.map((s) => `${s.sha1}  ${s.file}`)))
    .sort((a, b) => a.slice(42).localeCompare(b.slice(42)))
  fs.writeFileSync(path.join(VISUAL_DIR, 'shots.sha1'), manifest.join('\n') + '\n')
}
